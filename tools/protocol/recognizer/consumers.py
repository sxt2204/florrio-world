"""Trace same-width sparse values to their native consumers."""

from collections import defaultdict

from .instructions import calls, immediate, memory_offset, only, section_match, switches

NORMALIZE_BYTE = ('f64.convert_i32_u', 'f64.const 0x1.fep+7', 'f64.div', 'f32.demote_f64')


def _store(branch, operation):
    if len(branch) >= 3 and branch[-2].startswith('br ') and branch[-1] == 'end':
        return memory_offset(branch[-3], operation)
    return None


def byte_destination(branch):
    if branch[-7:-3] == ('i32.load8_u', 'else', 'i32.const 0', 'end'):
        return _store(branch, 'i32.store8')
    return None


def _from_slot(slots, offset):
    return only(field for field, destination in slots.items() if destination == offset)


def _string_destination(branch):
    # libc++ copies the pointer/capacity pair, then the size/short-string tag.
    offset = _store(branch, 'i32.store')
    if offset is not None and offset >= 8 and any(
            memory_offset(op, 'i64.store') == offset - 8 for op in branch[-12:]):
        if f'i32.load8_s offset={offset + 3}' in branch[-24:]:
            return offset - 8
    return None


def _display_slots(body):
    slots = {}
    for index, window in section_match(body, ('local.get 0', None, None, None, 'i32.add',
                                              None, 'select', None)):
        output = memory_offset(window[-1], 'i32.store')
        offset = immediate(window[3], 'i32.const')
        if (output in (36, 48) and offset is not None
                and body[index-1:index] == (f'i32.store offset={output+4}',)
                and f'i32.load8_u offset={offset+11}' in body[max(0, index-20):index]):
            slots[output] = offset
    return (slots[36], slots[48]) if set(slots) == {36, 48} else None


def _appearance_roles(branches, by_getter, appearance):
    if appearance is None:
        return {}
    hud, (display, metadata) = appearance
    name_pairs = set()
    for fields in by_getter.values():
        slots = {field: _string_destination(branches[field]) for field in fields}
        left, right = (_from_slot(slots, offset) for offset in (display, metadata))
        if left is not None and right is not None and left != right:
            name_pairs.add((left, right))
    result = {}
    if pair := only(name_pairs):
        result.update(zip(('name', 'name_metadata'), pair))
    # The first two appearance values are normalized health and shield. Resolve
    # both through the same native component rather than their storage order.
    health_pairs = set()
    for _, window in section_match(hud, ('local.get 0', None, None, *NORMALIZE_BYTE,
                                         'f32.store', 'local.get 0', None, None,
                                         *NORMALIZE_BYTE, 'f32.store offset=4')):
        if window[1] == window[9]:
            health_pairs.add((memory_offset(window[2], 'i32.load8_u'),
                              memory_offset(window[10], 'i32.load8_u')))
    if pair := only(health_pairs):
        choices = set()
        for fields in by_getter.values():
            slots = {field: offset for field in fields
                     if (offset := byte_destination(branches[field])) is not None}
            if len(slots) != 3 or len(fields) != 3:
                continue
            health, shield = (_from_slot(slots, offset) for offset in pair)
            if health is not None and shield is not None and health != shield:
                choices.add((health, shield, next(iter(slots.keys() - {health, shield}))))
        if match := only(choices):
            result.update(zip(('health', 'shield', 'health_flags'), match))
    return result


def _camera_roles(by_getter, branches, functions):
    candidates = {}
    for getter, ids in by_getter.items():
        fields = {field: _store(branches[field], 'f32.store') for field in ids
                  if branches[field][:1] == ('block (result f32)',)
                  and 'f32.load align=1' in branches[field]}
        if len(fields) == 2 and None not in fields.values():
            candidates[getter] = fields
    found = set()
    for body in functions:
        if 'f32.store offset=4' not in body or 'f32.store offset=8' not in body:
            continue
        for fields in candidates.values():
            for x, y in (tuple(fields), tuple(reversed(fields))):
                a, b = fields[x], fields[y]
                pattern = (None, None, f'f32.load offset={a}', f'f32.store offset={a+4}',
                           None, None, f'f32.load offset={b}', f'f32.store offset={b+4}')
                if f'f32.load offset={a}' not in body or f'f32.load offset={b}' not in body:
                    continue
                if any(row[0] == row[1] == row[4] == row[5] and row[0].startswith('local.get ')
                       for _, row in section_match(body, pattern)):
                    # Native view reset seeds the camera X then Y interpolators.
                    found.add((x, y))
    pair = only(found)
    return dict(zip(('camera_x', 'camera_y'), pair)) if pair else {}


def _slot_roles(fields, functions):
    choices = set()
    for body in functions:
        if 'f64.const 0x1.fep+7' not in body:
            continue
        for index, row in section_match(body, (None, None, 'i32.eq', 'br_if 1')):
            if not row[0].startswith('local.tee '):
                continue
            slot = _from_slot(fields, memory_offset(row[1], 'i32.load8_u'))
            if slot is None:
                continue
            local = row[0].replace('.tee ', '.get ')
            for _, amount in section_match(body[index+4:index+42], (local, None, *NORMALIZE_BYTE)):
                health = _from_slot(fields, memory_offset(amount[1], 'i32.load8_u'))
                if health is not None and slot != health:
                    choices.add((slot, health))
    pair = only(choices)
    return dict(zip(('slot_index', 'slot_health'), pair)) if pair else {}


def _player_roles(fields, byte_fields, branches, functions):
    flag_fields = {field: _store(branches[field], 'i32.store') for field in fields
                   if 'i32.const 127' in branches[field]}
    choices = set()
    for body in functions:
        if 'f64.const 0x1.921fb54442d18p+2' not in body:
            continue
        for _, row in section_match(body, ('local.get 0', 'local.get 1', None, 'f64.convert_i32_u',
                                           'f64.const 0x1.921fb54442d18p+2', 'f64.mul',
                                           'f64.const 0x1.fep+7', 'f64.div',
                                           'f32.demote_f64', 'f32.store offset=20')):
            gaze = _from_slot(byte_fields, memory_offset(row[2], 'i32.load8_u'))
            if gaze is None:
                continue
            flags = only(field for i, op in enumerate(body[:16])
                         if i > 0 and body[i-1] == 'local.get 1'
                         and (offset := memory_offset(op, 'i32.load')) is not None
                         and (field := _from_slot(flag_fields, offset)) is not None)
            if flags is not None:
                choices.add((gaze, flags))
    pair = only(choices)
    return dict(zip(('gaze', 'flower_flags'), pair)) if pair else {}


def _style_roles(getter, byte_fields, functions):
    if len(byte_fields) != 2 or len(set(byte_fields.values())) != 2 or len(getter) < 3:
        return {}
    if getter[0] != 'local.get 0' or not getter[1].startswith('i32.load offset='):
        return {}
    layer = set()
    for body in functions:
        if getter[1] not in body:
            continue
        pattern = (None, 'end', 'i32.const 255', 'i32.and', None, 'i32.eq')
        for index, row in section_match(body, pattern):
            field = _from_slot(byte_fields, memory_offset(row[0], 'i32.load8_u'))
            if field is None:
                continue
            local = body[index-1]
            if local.startswith('local.get ') and any(
                    any(op == local.replace('.get ', f'.{store} ') for store in ('set', 'tee'))
                    for _, (_, op) in section_match(body[max(0, index-24):index-1], (getter[1], None))):
                layer.add(field)
    if (match := only(layer)) is not None:
        return {'render_layer': match, 'render_flags': next(iter(byte_fields.keys() - {match}))}
    return {}


def _clock_destination(branch):
    width = _store(branch, 'f64.store')
    if (width is None or 'f64.load align=1' not in branch
            or branch[1] != 'i32.load' or branch[3] != 'block'):
        return None
    load = memory_offset(branch[10], 'i32.load')
    if load is None or branch[8] != 'if' or not branch[5].startswith('i32.load8_u offset='):
        return None
    displacement = immediate(branch[11], 'i32.const')
    if displacement is not None:
        if branch[12] not in ('i32.add', 'i32.sub'):
            return None
        width += displacement if branch[12] == 'i32.add' else -displacement
    return (load, branch[5], branch[6]), width


def clock_roles(branches, functions):
    groups = defaultdict(dict)
    for field, branch in branches.items():
        if len(branch) >= 15 and (location := _clock_destination(branch)):
            group, slot = location
            groups[group][field] = slot
    found = set()
    for (owner, _, _), fields in groups.items():
        if len(fields) != 2:
            continue
        for body in functions:
            if 'f64.const -0x1.518p+15' not in body:
                continue
            for i, row in section_match(body, (f'i32.load offset={owner+8}', None, None, None, None)):
                offset = memory_offset(row[1], 'f64.load')
                cursor = 2
                if offset is None and (base := immediate(row[1], 'i32.const')) is not None:
                    offset = memory_offset(row[3], 'f64.load')
                    cursor = 4
                    if offset is not None and row[2] in ('i32.add', 'i32.sub'):
                        offset += base if row[2] == 'i32.add' else -base
                unix = _from_slot(fields, offset)
                if unix is None or not row[cursor].startswith('local.set '):
                    continue
                # Match the same local used in a 43,200-second availability cycle.
                pattern = (row[cursor].replace('.set ', '.get '), None, 'f64.load', 'f64.sub',
                           'f64.const -0x1.518p+15', 'f64.div')
                if any(section_match(body[i+3:i+67], pattern)):
                    found.add((unix, next(iter(fields.keys() - {unix}))))
    pair = only(found)
    return dict(zip(('unix_seconds', 'monotonic_milliseconds'), pair)) if pair else {}


def _view_variant(module, branches, field_getters, getter):
    candidates = []
    for field, branch in branches.items():
        if field_getters[field] != getter or len(branch) > 20:
            continue
        helpers = calls(branch)
        if len(helpers) != 2 or helpers[0] != getter:
            continue
        code = module.functions.get(helpers[1], ())
        if ('i32.load8_u' in code and 'i32.const 127' in code
                and any(labels == [0, 1, 2] for _, labels, _ in switches(code))):
            candidates.append(field)
    return only(candidates)


def _indexed_slot_handles(branches, fields, tag):
    if tag is None:
        return None
    # A positive-delta tag selects an entry with a 12-byte native link stride.
    return only(field for field in fields
                if 'i32.xor' in branches[field] and 'i32.const 24' in branches[field]
                and any(section_match(branches[field], ('i32.const 12', 'i32.mul', 'i32.add')))
                and any(section_match(branches[field], (f'i32.const {tag}', 'i32.xor', None, 'i32.eqz'))))


def _animation_roles(module, by_getter, branches):
    """Separate the animated mob flag from the web flag by initialized state."""
    choices = defaultdict(set)
    for getter, fields in by_getter.items():
        if len(fields) != 1 or byte_destination(branches[fields[0]]) is None:
            continue
        body = module.functions[getter]
        for index, row in section_match(body, ('i32.const 0', None, None, None, 'i32.store offset=8')):
            offset = memory_offset(row[1], 'i32.store8')
            if offset != byte_destination(branches[fields[0]]) or offset != 12:
                continue
            if body[index+5:index+10] == (
                    row[2], 'i64.const 0', 'i64.store offset=16 align=4',
                    row[2], 'i64.const 0') and body[index+10:index+11] == ('i64.store offset=21 align=1',):
                choices['web_flags'].add(fields[0])
            if body[index-4:index] == (row[2], 'i32.const 0', 'i32.store offset=16', row[2]):
                choices['mob_state'].add(fields[0])
    return {role: field for role, fields in choices.items() if (field := only(fields)) is not None}


def consumer_roles(module, world, branches, field_getters, tag):
    by_getter = defaultdict(list)
    for field, getter in field_getters.items():
        if getter is not None:
            by_getter[getter].append(field)
    functions = [body for fn, body in module.functions.items() if fn != world]
    appearance = only((body, slots) for body in functions if 'i32.store offset=48' in body
                      and 'i32.store offset=36' in body and (slots := _display_slots(body)))
    result = _appearance_roles(branches, by_getter, appearance)
    result.update(_camera_roles(by_getter, branches, functions))
    result.update(clock_roles(branches, functions))
    result.update(_animation_roles(module, by_getter, branches))
    if (view := field_getters.get(result.get('camera_x'))) is not None:
        if (field := _view_variant(module, branches, field_getters, view)) is not None:
            result['death_source'] = field
    choices = defaultdict(set)
    for getter, fields in by_getter.items():
        byte_fields = {field: offset for field in fields
                       if (offset := byte_destination(branches[field])) is not None}
        if not byte_fields:
            continue
        found = _style_roles(module.functions[getter], byte_fields, functions)
        if len(fields) == 2:
            for role, field in found.items():
                choices[role].add(field)
        if len(fields) >= 4:
            slot = _slot_roles(byte_fields, functions)
            if slot and (petals := _indexed_slot_handles(branches, fields, tag)) is not None:
                slot['slot_petals'] = petals
            if slot and len(fields) <= 6:
                for role, field in slot.items():
                    choices[role].add(field)
            if len(fields) >= 8:
                for role, field in _player_roles(fields, byte_fields, branches, functions).items():
                    choices[role].add(field)
    result.update({role: field for role, fields in choices.items() if (field := only(fields)) is not None})
    return result
