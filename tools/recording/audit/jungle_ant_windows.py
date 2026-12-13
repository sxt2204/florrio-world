"""Small, credential-free motion witnesses from jungle_ant_motion caches.

These are measurements, not an extraction of hidden server AI constants.  The
optional waveform fit keeps its response at a stated hypothesis of 8 / second.
"""

import argparse
import json
import math
from pathlib import Path
import pickle
import statistics
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.audit.jungle_ant_motion import (
    ANGLE, EFFECT, EXPLICIT, FLAGS, FULL, HEALTH, KINDS, OFFSET, OWNER, RADIUS,
    RELATIVE, SEQ, STATE, TICK, X, Y, distribution, samples,
)


WINDOWS = [
    ('Ant-Hell-3', 'page:37641.76', 22361248, 806771, 806926, 'idle_wave_fit'),
    ('Ant-Hell-3', 'page:37641.80', 5524009, 808505, 809500, 'idle_long_worker'),
    ('Ant-Hell-3', 'page:37641.77', 32247877, 808692, 809332, 'idle_baby'),
    ('Ant-Hell-3', 'page:37641.76', 10635540, 809651, 810361, 'idle_soldier'),
    ('Ant-Hell-3', 'page:37641.76', 29994998, 808386, 808581, 'idle_queen'),
    ('Ant-Hell-3', 'page:37641.78', 26519170, 812023, 812483, 'idle_termite_worker'),
    ('Ant-Hell-3', 'page:37641.77', 25822948, 814842, 815602, 'idle_termite_soldier'),
    ('Ant-Hell-3', 'page:37641.77', 23142000, 812412, 812802, 'idle_termite_baby'),
    ('Jungle-2', 'page:37641.46', 9551988, 1030690, 1030980, 'idle_overmind'),
]

POINT_COLUMNS = ['tick', 'serverSeconds', 'sequence', 'offset', 'relativeMs',
                 'x', 'y', 'angleU16', 'normalizedHealthU8', 'mobState',
                 'radius', 'ownerHandle', 'mobFlags', 'effectFlags',
                 'explicitXY', 'latestFullTick']


def intervals(data, key, rows):
    result = []
    for a, b in zip(rows, rows[1:]):
        t0 = data['clocks'].get(key[:2] + (int(a[TICK]),))
        t1 = data['clocks'].get(key[:2] + (int(b[TICK]),))
        if not (t0 is not None and t1 is not None and .005 <= t1 - t0 <= .35
                and 0 < b[TICK] - a[TICK] <= 6 and a[FULL] == b[FULL]
                and a[EXPLICIT] and b[EXPLICIT] and a[HEALTH] == b[HEALTH] > 0
                and a[STATE] == b[STATE] and a[EFFECT] == b[EFFECT] == 0):
            continue
        speed = math.hypot(b[X] - a[X], b[Y] - a[Y]) / (t1 - t0)
        result.append((t0, t1, speed))
    return result


def pulse_fit(values, period_bounds=(2.7, 3.7)):
    """Fit A*cos(pi*(t-phase)/P)^4 through a linear response, k=8/s.

    The two Fourier harmonics are averaged across each observed interval before
    comparison.  A is an unconstrained linear least-squares amplitude.  A small
    deterministic grid/refinement avoids adding scipy as an audit dependency.
    """
    base = values[0][0]
    values = [(a-base, b-base, v) for a, b, v in values]

    def score(period, phase):
        w = math.tau / period
        predicted = []
        for a, b, _ in values:
            wave = 3 / 8
            for harmonic, coefficient in ((1, .5), (2, .125)):
                omega = harmonic * w
                gain = 8 / math.hypot(8, omega)
                lag = math.atan(omega / 8)
                wave += coefficient * gain * (
                    math.sin(omega*(b-phase)-lag) -
                    math.sin(omega*(a-phase)-lag)) / (omega*(b-a))
            predicted.append(wave)
        amplitude = sum(v*p for (_, _, v), p in zip(values, predicted)) / sum(p*p for p in predicted)
        mse = sum((v-amplitude*p)**2 for (_, _, v), p in zip(values, predicted)) / len(values)
        return mse, amplitude, period, phase

    best = min(score(period_bounds[0]+i*(period_bounds[1]-period_bounds[0])/50,
                     j*(period_bounds[0]+i*(period_bounds[1]-period_bounds[0])/50)/80)
               for i in range(51) for j in range(80))
    step_period, step_phase = .02, best[2] / 80
    for _ in range(8):
        _, _, period, phase = best
        best = min(score(period+i*step_period, phase+j*step_phase)
                   for i in range(-2, 3) for j in range(-2, 3))
        step_period /= 3
        step_phase /= 3
    mse, amplitude, period, phase = best
    return dict(status='RECORDING-FIT, response and waveform assumed',
                drive='A * cos(pi * (serverSeconds-base-phase) / period)^4',
                linearResponsePerSecond=8, fittedDrivePeak=amplitude,
                fittedPeriodSeconds=period, fittedPhaseSeconds=phase,
                serverBaseSeconds=base, rmsSpeedResidual=math.sqrt(mse),
                intervals=len(values))


def window(data, key, start, end, label):
    rows = [r for r in samples(data['tracks'][key]) if start <= r[TICK] <= end]
    values = intervals(data, key, rows)
    peaks = [(a+b)/2 for i, (a, b, v) in enumerate(values[1:-1], 1)
             if v > 90 and v >= values[i-1][2] and v > values[i+1][2]]
    periods = [b-a for a, b in zip(peaks, peaks[1:]) if 2.3 < b-a < 3.8]
    points = [[int(r[TICK]), data['clocks'].get(key[:2] + (int(r[TICK]),)),
               int(r[SEQ]), int(r[OFFSET]), r[RELATIVE], r[X], r[Y],
               int(r[ANGLE]), int(r[HEALTH]), int(r[STATE]), r[RADIUS],
               int(r[OWNER]), int(r[FLAGS]), int(r[EFFECT]), int(r[EXPLICIT]),
               int(r[FULL])] for r in rows]
    result = dict(label=label, connection=key[0], epoch=key[1], handle=key[2],
                  mob=data['meta'][key]['mob'], points=points,
                  intervalSpeeds=distribution([v for _, _, v in values]),
                  observedPeakSpacingSeconds=periods)
    if periods:
        result['medianObservedPeakSpacingSeconds'] = statistics.median(periods)
    if label == 'idle_wave_fit':
        # The first two full pulses are the selected uncongested fit witness.
        result['waveformFit'] = pulse_fit([v for v in values if v[1]-values[0][0] <= 6])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache-prefix', default='/tmp/florr-jungle-')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    caches = {}
    for recording in ('Ant-Hell-3', 'Jungle-2'):
        with Path(args.cache_prefix + recording + '-ant.pickle').open('rb') as stream:
            caches[recording] = pickle.load(stream)
    result = dict(schema='recording.jungle-ant-windows/1', pointColumns=POINT_COLUMNS,
                  buildHash='ecbdece7e3bb3115707365a1ca941ac2111d620c',
                  spec='docs/protocol/evidence/jungle-ecbdece7-recording-spec.json',
                  clockField=49, windows=[],
                  limitations=['Physical connections and epochs stay separate in every motion window.',
                               'health is a normalized byte, not absolute mob health.',
                               'These selected intervals are witnesses, not independent population samples.',
                               'Peak spacing is a sampled interval, not an exact AI timer.',
                               'Waveform and damping in waveformFit are stated assumptions.'])
    for recording, connection, handle, start, end, label in WINDOWS:
        item = window(caches[recording], (connection, 1, handle), start, end, label)
        item['recording'] = recording
        result['windows'].append(item)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    for item in result['windows']:
        print(item['recording'], item['label'], item['handle'],
              'points', len(item['points']), 'period', item.get('medianObservedPeakSpacingSeconds'))
        if 'waveformFit' in item:
            print(json.dumps(item['waveformFit']))


if __name__ == '__main__':
    main()
