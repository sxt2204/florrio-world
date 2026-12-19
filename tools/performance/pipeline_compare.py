#!/usr/bin/env python3
"""Run isolated 300-player pipeline comparisons and retain raw results/rusage."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=Path("build/performance/world_benchmark"))
    parser.add_argument("--before", type=Path, help="saved pre-change benchmark (unpaced only)")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--ticks", type=int, default=300)
    parser.add_argument("--warmup", type=int, default=100)
    parser.add_argument("--world-threads", type=int, default=0)
    parser.add_argument("--paced", action="store_true")
    args = parser.parse_args()
    if args.rounds < 1 or args.ticks < 10 or args.warmup < 0:
        parser.error("rounds >= 1, ticks >= 10 and warmup >= 0 are required")
    if args.before and args.paced:
        parser.error("the saved pre-change benchmark does not implement --paced")
    if not hasattr(os, "wait4"):
        parser.error("child resource measurement requires os.wait4 (macOS/Linux)")
    args.output.mkdir(parents=True, exist_ok=True)
    common = ["--map", "garden", "--all-worlds", "--world-threads", str(args.world_threads),
              "--players", "300", "--distribute", "--spread", "--random-moving",
              "--loadout", "mixed", "--step-ms", "50", "--warmup", str(args.warmup),
              "--ticks", str(args.ticks)]
    modes = (["before"] if args.before else []) + ["serial", "frozen", "overlap"]
    binaries = {"after": str(args.binary.resolve())}
    if args.before:
        binaries["before"] = str(args.before.resolve())
    manifest = {"platform": platform.platform(), "logicalCpus": os.cpu_count(),
                "binaries": {name: {"path": path,
                    "sha256": hashlib.sha256(Path(path).read_bytes()).hexdigest()}
                    for name, path in binaries.items()},
                "commonArguments": common, "paced": args.paced, "runs": []}
    values = {mode: [] for mode in modes}
    for index in range(args.rounds):
        # Alternate direction and rotate the starting mode to reduce order bias.
        order = modes[index % len(modes):] + modes[:index % len(modes)]
        if index % 2:
            order = list(reversed(order))
        for mode in order:
            stem = args.output / f"round-{index + 1}-{mode}"
            command = [binaries["before" if mode == "before" else "after"], *common]
            if mode != "before":
                command += ["--pipeline", mode]
            if args.paced:
                command.append("--paced")
            if stem.with_suffix(".jsonl").exists():
                raise RuntimeError(f"Refusing to overwrite {stem}.jsonl")
            with stem.with_suffix(".jsonl").open("w") as out, stem.with_suffix(".log").open("w") as err:
                started = time.monotonic()
                process = subprocess.Popen(command, stdout=out, stderr=err)
                _, status, usage = os.wait4(process.pid, 0)
                process.returncode = os.waitstatus_to_exitcode(status)
            resource = {"command": command, "exitCode": process.returncode,
                        "wallSeconds": time.monotonic() - started,
                        "userSeconds": usage.ru_utime, "systemSeconds": usage.ru_stime,
                        "maxRssBytes": usage.ru_maxrss * (1 if sys.platform == "darwin" else 1024)}
            stem.with_suffix(".resource.json").write_text(json.dumps(resource, indent=2) + "\n")
            manifest["runs"].append({"round": index + 1, "mode": mode, "file": stem.name,
                                     "resource": resource})
            (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
            if process.returncode:
                raise RuntimeError(f"{stem.name} failed ({process.returncode}); inspect its .log")
            result = json.loads(stem.with_suffix(".jsonl").read_text())
            if result["movedClients"] != 300 or result["publishes"] != result["ticks"]:
                raise RuntimeError(f"{stem.name} did not sustain the requested scene")
            values[mode].append((result, resource))
            print(f"{stem.name}: total={result['total']['meanMs']:.3f} ms "
                  f"tick={result['simulation']['meanMs']:.3f} ms "
                  f"publish={result['projection']['meanMs']:.3f} ms", flush=True)
    stages = ["simulation", "projection", "total", "cpu", "freeze", "snapshotRelease",
              "control", "callbackWait", "joinWait", "overlap", "snapshotAge"]
    summary = {}
    for mode, runs in values.items():
        item = {"runs": len(runs)}
        for stage in stages:
            distributions = [result[stage] for result, _ in runs if result.get(stage)]
            if not distributions:
                continue
            item[stage] = {"runMeanMs": [value["meanMs"] for value in distributions],
                           "meanMs": statistics.mean(value["meanMs"] for value in distributions),
                           "medianRunP99Ms": statistics.median(value["p99Ms"] for value in distributions),
                           "maxMs": max(value["maxMs"] for value in distributions),
                           "overBudget": sum(value["overBudget"] for value in distributions)}
        item["peakRssBytes"] = max(resource["maxRssBytes"] for _, resource in runs)
        for field in ["snapshotBytesMean", "snapshotBytesMax", "frozenEntitiesMean", "frozenViewsMean"]:
            samples = [result[field] for result, _ in runs if field in result]
            if samples:
                item[field] = max(samples) if field.endswith("Max") else statistics.mean(samples)
        summary[mode] = item
    (args.output / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    main()
