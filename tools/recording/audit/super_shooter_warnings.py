"""Static, hash-bound warning consumers; use the existing Wasm Module reader."""
from pathlib import Path
import hashlib
import json
import struct
import argparse
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.protocol.recognizer.module import Module

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output-dir', type=Path, required=True)
OUT = parser.parse_args().output_dir
OUT.mkdir(parents=True, exist_ok=True)
BUILDS = [
    dict(build='52618cae', cache='current', sha='049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42', definition=484,
         constructor=1286, slots=[234,279,294], vtable=4432768, drawOffset=36,
         drawSlot=3247, draw=7529, helper=1101, mask2=2533, mask4=438,
         sourceEntityOffset=136, sourceMobOffset=100),
    dict(build='367f7f58', cache='367f7f58', sha='0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10', definition=490,
         constructor=1320, slots=[413,458,473], vtable=4455892, drawOffset=32,
         drawSlot=5404, draw=6475, helper=1330, mask2=2472, mask4=438,
         sourceEntityOffset=148, sourceMobOffset=96),
    dict(build='b7216fcf', cache='b7216fcf', sha='5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633', definition=487,
         constructor=1315, slots=[413,458,473], vtable=4291560, drawOffset=32,
         drawSlot=2858, draw=6157, helper=1325, mask2=2476, mask4=442,
         sourceEntityOffset=136, sourceMobOffset=96),
]

def snippet(m, function, start, end, label):
    body = m.functions[function]
    return dict(label=label, function=function, startInstruction=start, endInstructionExclusive=end,
                instructions=list(body[start:end]))

rows=[]
for cfg in BUILDS:
    path=ROOT/'reference'/cfg['build']/'client.wasm'
    assert hashlib.sha256(path.read_bytes()).hexdigest()==cfg['sha']
    m=Module(path)
    assert m.sha256==cfg['sha']
    for slot in cfg['slots']:
        assert m.table[slot]==cfg['constructor']
    constructor=m.functions[cfg['constructor']]
    assert constructor[14:16]==(f'i32.const {cfg["vtable"]}', 'i32.store')
    drawslot=struct.unpack('<I',m.data_at(cfg['vtable']+cfg['drawOffset'],4))[0]
    assert drawslot==cfg['drawSlot'] and m.table[drawslot]==cfg['draw']
    body=m.functions[cfg['draw']]; helper=m.functions[cfg['helper']]
    assert body[cfg['mask2']-2:cfg['mask2']+4]==('i32.load offset=4','i32.load8_u offset=12','i32.const 2','i32.and','i32.const 1','i32.shr_u')
    assert helper[cfg['mask4']-2:cfg['mask4']+4]==('i32.load offset=4','i32.load8_u offset=12','i32.const 4','i32.and','i32.const 2','i32.shr_u')
    assert helper[306:313] == ('local.get 3',f'i32.load offset={cfg["sourceEntityOffset"]}',helper[308],'i32.eqz','br_if 0',helper[311],f'i32.load offset={cfg["sourceMobOffset"]}')
    assert helper[321:324]==('i32.const 56','i32.sub','br_table 1 2 2 2 2 2 2 2 2 2 2 2 2 2 2 1 0')
    assert helper[326:329]==('i32.const 11','i32.ne','br_if 1')
    assert f'call {cfg["helper"]}' in body
    selected=[
        snippet(m,cfg['definition'],1042,1056,'Hornet definition type and constructor table slot'),
        snippet(m,cfg['definition'],7964,7978,'Wasp definition type and constructor table slot'),
        snippet(m,cfg['definition'],12293,12299,'Mecha Wasp definition type'),
        snippet(m,cfg['definition'],12629,12632,'Mecha Wasp constructor slot at scratch definition+144'),
        snippet(m,cfg['constructor'],0,len(constructor),'Shared renderer constructor/vtable'),
        snippet(m,cfg['draw'],cfg['mask2']-5,cfg['mask2']+70,'Mob state mask2 and eased antenna weight'),
        snippet(m,cfg['draw'],cfg['mask2']+50,cfg['mask2']+145,'Antenna oscillation amplitude0.2 and phase0.03*clockMilliseconds'),
        snippet(m,cfg['helper'],297,330,'Real attached source resolution and Hornet11/Wasp56/MechaWasp71 type gate'),
        snippet(m,cfg['helper'],cfg['mask4']-3,cfg['mask4']+56,'Source mob state mask4 and eased missile weight'),
        snippet(m,cfg['helper'],573 if cfg['build']!='b7216fcf' else 577,705 if cfg['build']!='b7216fcf' else 709,'Missile oscillation amplitude0.2 and phase0.03*clockMilliseconds'),
    ]
    excerpt=OUT/(cfg['build']+'-warning-excerpts.txt')
    excerpt.write_text('\n\n'.join(s['label']+'\n'+'\n'.join(f'f{s["function"]}:{s["startInstruction"]+i} {line}' for i,line in enumerate(s['instructions'])) for s in selected)+'\n')
    rows.append(dict(path=str(path.relative_to(ROOT)),sha256=cfg['sha'],build=cfg['build'],
                     typeConstructorSlots=dict(zip(['hornet11','wasp56','mechaWasp71'],cfg['slots'])),
                     sharedConstructorFunction=cfg['constructor'],vtableAddress=cfg['vtable'],
                     drawVtableOffset=cfg['drawOffset'],drawTableSlot=drawslot,sharedDrawFunction=cfg['draw'],
                     missileHelperFunction=cfg['helper'],mobStateMask2Instruction=cfg['mask2'],
                     sourceMobStateMask4Instruction=cfg['mask4'],
                     attachedSourceEntityOffset=cfg['sourceEntityOffset'],
                     excerptFile=excerpt.name,
                     evidence=[{k:v for k,v in s.items() if k!='instructions'} for s in selected]))

result=dict(schema='world.hornet-wasp-native-warnings/1',evidenceType='static-original-wasm',
            coordinates='Zero-based instruction indices in tools.protocol.recognizer.module.Module.functions; imports included in Wasm function indices.',
            observations=[
                'All three species share the same original mob draw function in each inspected build.',
                'Mob state mask0x02 controls an eased vibration weight in the paired antenna drawing path.',
                'The shared missile helper resolves a real attached source and accepts mob types11,56,71; source mob state mask0x04 controls an eased missile vibration weight.',
                'The native oscillation uses amplitude0.2 times the eased weight and sin of0.03 times monotonic milliseconds; both drawing paths contain this waveform.',
                'The current52618cae client retains both warning consumers. No new client drawing is necessary.',
            ],
            implementationImplications=[
                'Project mob_state2 for summon warning and mob_state4 for spin warning, preserving aggro bit1 independently.',
                'Spin warning must retain a real missile attached via attached_source. petal_owner alone does not feed the current helper entity+136 source lookup.',
                'No additional projectile_flags warning bit is read by this branch; source mob_state is the switch.',
            ],builds=rows,
            currentAttachmentFieldEvidence='reference/52618cae/evidence/entity/projection-fields.json:attached_source100 writes entity+136; petal_owner101 writes entity+148.',
            limitations=[
                'Static code establishes renderer support and bit semantics, not server AI timing, spin movement, projectile cadence, summon caps or actual runtime display.',
                'Antenna/missile names describe the original geometry/call paths; no browser execution was performed in this audit.',
            ])
(OUT/'native-warning-evidence.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
print(OUT/'native-warning-evidence.json')
