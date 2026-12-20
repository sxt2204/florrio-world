"""Generate the resolved Hel parameter reference without changing source provenance."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.catalog.generate import mob_derived, petal_derived


ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / 'docs/protocol/evidence/hel-mob-parameters.json'
MOBS = (18, 55, 58, 59, 60, 61, 63)
PETALS = (9, 46, 61, 67, 75, 76, 80, 102)


def resolved_rarities(row, derive):
    """Client rarity objects are shallow deltas; a present tooltip replaces it all."""
    state, source_rarity, result = {}, None, []
    for entry in row['rarities']:
        raw = entry.get('raw', {})
        if raw:
            state.update(raw)
            source_rarity = entry['rarity']
        result.append(dict(
            rarity=entry['rarity'], rawStatus=entry['status'],
            sourceRarity=source_rarity, values=derive(state),
            properties={key: value for key, value in state.items() if key != 'tooltip'},
        ))
    return result


def parameters(catalog, behaviors):
    mobs = {row['id']: row for row in catalog['mobs']}
    result = []
    for kind in MOBS:
        row = mobs[kind]
        source = mobs[row['parentId']] if 'parentId' in row else row
        entry = dict(
            id=kind, sid=row['sid'], catalogStatus=row['status'],
            evidence=row['evidence'], simulation=row['simulation'],
            drops=source['drops'],
            rarities=resolved_rarities(source, mob_derived),
            behavior=behaviors['mobs'][row['sid']],
        )
        if source is not row:
            entry.update(statParentId=source['id'], sourceRawStatus='missing',
                         inheritance='Runtime body statistics and drops inherit the head; '
                                     'the client has no separate exported body record.')
        result.append(entry)
    return dict(
        schema='world.hel-mob-parameters/1', clientBuild=catalog['clientBuild'],
        sources=catalog['sources'], behaviorVersion=behaviors['version'],
        notes=[
            'Displayed client statistics and drop base chances preserve the frozen client export.',
            'Rarity deltas are shallowly merged before deriving values; rawStatus remains exported/empty.',
            'Geometry and behavior include recording fits and local choices; see docs/protocol/hel-mobs.md.',
            'The name-only Centipede body uses the head runtime statistics; its missing export stays explicit.',
            'Square is a universal rare replacement; none was observed in the Hel recording.',
        ],
        mobs=result,
        petals=[dict(id=row['id'], sid=row['sid'], evidence=row['evidence'],
                     rarities=resolved_rarities(row, lambda raw: petal_derived(raw, row['sid'])))
                for row in catalog['petals'] if row['id'] in PETALS],
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    catalog = json.loads((ROOT / 'data/catalog/catalog.json').read_text())
    behaviors = json.loads((ROOT / 'data/behaviors/behaviors.json').read_text())
    rendered = json.dumps(parameters(catalog, behaviors), ensure_ascii=False, indent=2) + '\n'
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text() != rendered:
            raise SystemExit('Hel parameter reference is stale; run python3 -m tools.catalog.hel_report')
        print('Hel parameter reference is current')
    else:
        OUTPUT.write_text(rendered)
        print(f'Wrote {OUTPUT}')


if __name__ == '__main__':
    main()
