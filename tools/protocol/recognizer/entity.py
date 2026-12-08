"""Recover snapshot headers, field consumers and the minimal full entity layout."""

from collections import Counter, defaultdict
import math

from .consumers import byte_destination, consumer_roles
from .full import recognize_full, reference_slot
from .instructions import calls, immediate, memory_offset, only, section_match, sparse_switch, switches
from .signatures import describe, match_roles


def _single_bit(value):
    return value is not None and 0 < value < 256 and not value & (value-1)


def _const(body, index):
    return immediate(body[index], 'i32.const')


def _component_switch(body):
    for index, labels, ranges in switches(body):
        if not 20 <= len(labels) <= 32 or labels != list(range(1, len(labels))) + [0]:
            continue
        if body[index-1] != 'i32.sub' or not all(label in ranges for label in labels):
            continue
        first = _const(body, index-2)
        if first is None or first < 2 or ranges[labels[-1]][1] != ranges[labels[0]][0]:
            continue
        return {first - 1: ranges[labels[-1]],
                **{i: ranges[label] for i, label in enumerate(labels[:-1], first)}}
    return {}


def _header(module, body):
    arriving_signature = ('i32.load8_u offset=56', 'i32.const 1', 'i32.or', 'i32.store8 offset=56',
                          'end')
    for arriving_at, _ in section_match(body, arriving_signature):
        following = body[arriving_at+5:arriving_at+22]
        fulls = [_const(following, i) for i in range(1, min(10, len(following)-2))
                 if following[i+1:i+3] == ('i32.and', 'if') and _single_bit(_const(following, i))]
        if len(fulls) != 1:
            continue
        full = fulls[0]
        if body[arriving_at-4] == 'if' and body[arriving_at-5] == 'i32.and':
            arriving = _const(body, arriving_at-6)
        elif body[arriving_at-4] == 'i32.and':
            arriving = _const(body, arriving_at-5)
        elif body[arriving_at-9:arriving_at-2] == ('i32.const 24', 'i32.shl', 'i32.const 24',
                                                  'i32.shr_s', 'i32.const 0', 'i32.ge_s', 'if'):
            arriving = 128  # xor below confirms the sign bit is inverted on the wire
        else:
            continue
        for index in range(arriving_at+12, arriving_at+71):
            function = immediate(body[index], 'call')
            if function not in module.functions or body[index-6:index-3] != ('i32.and', 'i32.eqz', 'if'):
                continue
            installer = module.functions[function]
            components = _component_switch(installer)
            if not components:
                continue
            skip = _const(body, index-7)
            flags_local = body[index-1]
            bitmask = only(_const(window, 1) for _, window in section_match(
                installer[:36], ('local.get 2', None, 'i32.and', 'i32.eqz', 'if')))
            masks = {full, arriving, skip, bitmask}
            if not all(_single_bit(mask) for mask in masks) or len(masks) != 4:
                continue
            extended = only(value for i, op in enumerate(body[index+1:index+13000], index+1)
                            if op == flags_local and
                            body[i+2:i+5] == ('i32.and', 'i32.eqz', 'br_if 0')
                            and _single_bit(value := _const(body, i+1)) and value not in masks)
            if extended is None:
                continue
            xor = None
            decoded = body[arriving_at+5:arriving_at+12]
            for j, _ in section_match(decoded, (None, 'i32.xor', 'i32.const 255', 'i32.and')):
                if (value := _const(decoded, j)) is not None:
                    xor = value & 255
            if xor is None:
                local = decoded[0].replace('.get ', '.set ')
                xor = only(value & 255 for j in range(max(1, arriving_at-950), arriving_at-1)
                           if body[j+1:j+3] == ('i32.xor', local)
                           and (value := _const(body, j)) is not None)
            if xor is not None:
                return (dict(xor_mask=xor, full=full, arriving=arriving, skip_component_list=skip,
                             component_bitmask=bitmask, extended=extended),
                        function, index, flags_local, components)
    return {}, None, None, None, {}


def _angle(branch):
    return any(op.startswith('f64.const ') and
               math.isclose(float.fromhex(op.split()[1]), math.tau / 65535, rel_tol=1e-12)
               and branch[i+1] == 'f64.mul'
               for i, op in enumerate(branch[:-1])) and {'i32.load8_u', 'i32.or'} <= set(branch)


def _transform_roles(module, branches):
    angle = only(identity for identity, branch in branches.items() if _angle(branch))
    if angle is None:
        return {}, {}
    getter = calls(branches[angle])[0]
    targets = {}
    for field, branch in branches.items():
        if not calls(branch) or calls(branch)[0] != getter:
            continue
        cache = only(memory_offset(branch[i+1], 'f64.store') for i, op in enumerate(branch[1:-1], 1)
                     if op == 'f64.promote_f32' and memory_offset(branch[i-1], 'f32.load') is not None
                     and memory_offset(branch[i+1], 'f64.store') is not None)
        if cache is not None:
            targets[field] = cache
    roles, slots = {'angle': angle}, {}
    if len(targets) != 2 or len(set(targets.values())) != 2:
        return roles, slots
    # Follow interpolated destinations to the native two-component return value.
    snaps = {}
    for fn, body in module.functions.items():
        if len(body) > 1500 or not all(f'f64.load offset={offset}' in body for offset in targets.values()):
            continue
        destinations = {}
        for field, target in targets.items():
            for index, window in section_match(body, ('local.get 0', f'f64.load offset={target}', None)):
                local = window[2].replace('local.set ', 'local.get ')
                if local == window[2]:
                    continue
                stores = set()
                for j in range(index+3, len(body)-1):
                    if body[j-1:j+1] == ('local.get 0', local):
                        offset = memory_offset(body[j+1], 'f64.store')
                        if offset is not None:
                            stores.add(offset)
                    if body[j] in (window[2], local.replace('.get ', '.tee ')):
                        break
                if len(stores) == 1:
                    destinations[field] = stores.pop()
        if len(set(destinations.values())) == 2:
            snaps[fn] = destinations
    witnesses = set()
    for fn, body in module.functions.items():
        if '(param i32 i32)' not in module.decls[fn] or '(result' in module.decls[fn] or len(body) > 3500:
            continue
        for snap in set(calls(body)) & snaps.keys():
            start = body.index(f'call {snap}')
            outputs = {}
            for field, offset in snaps[snap].items():
                for index, window in section_match(body[start+1:], ('local.get 1', f'f64.load offset={offset}', None)):
                    if not window[2].startswith('br '):
                        continue
                    landing = start+index+3
                    local = next((body[j+1].replace('.set ', '.get ')
                                  for j in range(landing+1, min(landing+90, len(body)-1))
                                  if body[j] == 'end' and body[j+1].startswith('local.set ')), None)
                    if local:
                        result = only(memory_offset(store[-1], 'f64.store')
                                      for _, store in section_match(body[landing:], ('local.get 0', local, None))
                                      if memory_offset(store[-1], 'f64.store') in (0, 8))
                        if result is not None:
                            outputs[result] = field
                    break
            if set(outputs) == {0, 8}:
                witnesses.add((outputs[0], outputs[8]))
    if xy := only(witnesses):
        roles.update(position_x=xy[0], position_y=xy[1])
        slots = {'x': targets[xy[0]], 'y': targets[xy[1]]}
    return roles, slots


def _getter(body, installer_calls):
    for fn in calls(body[:14]):
        if fn in installer_calls:
            return fn
    return None


def component_getter(branch):
    if len(branch) >= 3 and branch[0] == 'local.get 0' and branch[2] == 'drop':
        return immediate(branch[1], 'call')
    return None


def component_signature(module, branch):
    return describe(module.functions.get(component_getter(branch), branch))


def _branch_presence(branch):
    """Join an inline component's guard to its installer case."""
    for _, window in section_match(branch[:12], (None, None, 'i32.and', None)):
        if window[3] != 'if' and not window[3].startswith('br_if '):
            continue
        flag = _const(window, 1)
        for op in branch[:6]:
            if (offset := memory_offset(op, 'i32.load8_u')) is not None and _single_bit(flag):
                return offset, flag
    return None


def _link_roles(module, branches, transform_getter):
    transform = module.functions.get(transform_getter, ())
    if transform[:1] != ('local.get 0',):
        return {}
    link_groups = defaultdict(dict)
    for field, branch in branches.items():
        if branch[:1] != ('block',) or 'i32.const 24' not in branch or len(branch) < 200:
            continue
        presence = _branch_presence(branch)
        if not presence:
            continue
        if (offset := reference_slot(branch)) is not None:
            link_groups[presence][field] = offset
    choices = set()
    for (byte, bit), fields in link_groups.items():
        if len(fields) != 2:
            continue
        # Transform composition follows only the source link. The other
        # reference in the pair is independent of the transform.
        for field, offset in fields.items():
            guard = (f'i32.load8_u offset={byte}', f'i32.const {bit}', 'i32.and')
            target = (f'i32.load offset={offset}', None, 'i32.eqz', None,
                      'drop', None, transform[1])
            if any(30 < len(body) < 240 and any(section_match(body, guard))
                   and any(section_match(body, target)) for body in module.functions.values()):
                choices.add((field, next(iter(fields.keys() - {field}))))
    pair = only(choices)
    return dict(zip(('attached_source', 'petal_owner'), pair)) if pair else {}


def _component_ids(component_matches, getters, named, field_getters, definitions):
    votes = defaultdict(set)
    for name, identity in named.items():
        role = definitions[name].get('component')
        getter = field_getters.get(identity)
        if role and getter is not None:
            votes[role].add(getters[getter])
    distinct = {role: key for role, keys in votes.items() if (key := only(keys)) is not None}
    counts = Counter(distinct.values())
    result = {role: key for role, key in distinct.items() if counts[key] == 1}
    result.update({role: key for role, key in component_matches.items()
                   if role not in votes and key not in distinct.values()})
    return result


def _field_type(name, definition, branch):
    if name == 'projectile_type':
        # The result is stored as u8. The preceding continuation/mask
        # machinery determines the wire width.
        return 'varuint' if branch.count('i32.const 127') >= 2 else 'B'
    return definition['type']


def _indexed_type(branch, tag):
    if tag is None or branch[-4:] != ('br 0', 'end', 'unreachable', 'end'):
        return None
    for index, _ in section_match(branch, (f'i32.const {tag}', 'i32.xor', None, 'i32.eqz')):
        tail = branch[index+4:]
        if len(tail) < 20 or not tail[0].startswith('br_if '):
            continue
        # The indexed string reader walks the source to its NUL, advances the
        # packet cursor, then copies the bytes into a 12-byte native string.
        string_scan = ('i32.load8_u', 'i32.eqz', 'br_if 1', None, 'i32.const 1',
                       'i32.add', None, None, None, None, 'i32.ne', 'br_if 0')
        string_store = ('i64.load offset=8', 'i64.store align=4', None, None,
                        'i32.load offset=16', 'i32.store offset=8')
        if (branch.count('loop') == 4 and tail.count('i32.store offset=8') == 3
                and any(section_match(tail[-10:-4], string_store))
                and any(section_match(tail, string_scan))):
            return 'indexed_string'
        if branch.count('loop') != 1:
            continue
        if tail[-5:-3] == ('i32.store8', 'br 0') and tail.count('i32.load8_u') == 1:
            return 'indexed_bytes'
        stride = ('i32.const 2', 'i32.shl', None, 'i32.add', 'i32.const 4', 'i32.sub')
        # Handles in reference nodes use a 12-byte native stride and update
        # backlinks after the same four-byte little-endian load.
        links = ('i32.const 12', 'i32.mul', None, 'i32.add', 'i32.const 12', 'i32.sub')
        if (any(section_match(tail[:22], links)) and tail.count('i32.load8_u') == 4
                and any(section_match(tail, ('i32.load8_u', 'i32.const 24', 'i32.shl', 'i32.or')))):
            return 'indexed_u32'
        if not any(section_match(tail[:20], stride)) or tail[-5:-3] != ('i32.store', 'br 0'):
            continue
        if any(section_match(tail, ('i32.load8_u', 'i32.const 24', 'i32.shl', 'i32.or'))):
            return 'indexed_u32'
        if any(section_match(tail, ('i32.const 28', 'i32.shl', None, 'i32.or'))):
            return 'indexed_varuint'
    return None


def _numeric_types(witnesses, branches, definitions, catalog, assigned, tag):
    by_signature = defaultdict(set)
    by_shape = defaultdict(set)
    # A short wrapper often only calls a helper. Its code alone cannot prove
    # whether it reads a string, a tagged union, or something else.
    for row in definitions.values():
        for example in row['examples']:
            by_signature[tuple(example['detail'])].add(row['type'])
    for kind, examples in catalog.items():
        for example in examples:
            by_signature[tuple(example['detail'])].add(kind)
            if kind in ('B', 'H', 'I', 'f', 'd', 'varuint'):
                by_shape[tuple(example['shape'])].add(kind)
    result = {}
    for field, witness in witnesses.items():
        if field in assigned:
            continue
        branch = branches[field]
        if byte_destination(branch) is not None:
            kind = 'B'
        elif (indexed := _indexed_type(branch, tag)) is not None:
            kind = indexed
        elif ('f32.load align=1' in branch and branch.count('f32.load align=1') == 1
              and any(op.startswith('f32.store') for op in branch[-4:]) and 'loop' not in branch
              and branch.count('i32.load offset=8') <= 2):
            kind = 'f'
        elif len(branch) >= 24:
            options = by_signature[witness['detail']] | by_shape[witness['shape']]
            if (branch.count('i32.const 127') >= 3 and not branch.count('loop')
                    and not any(op.startswith('call ') for op in branch[6:])
                    and branch[-3].startswith(('i32.store8', 'i32.store16', 'i32.store '))
                    and 'i32.shl' in branch and 'i32.or' in branch):
                options = options | {'varuint'}
            kind = only(options)
        else:
            kind = None
        if kind is not None:
            result[str(field)] = kind
    return result


def _token_witness(module, branch, installer_calls):
    fn = _getter(branch, installer_calls)
    getter = module.functions.get(fn, ())
    # Allocation width and getter instruction count disambiguate short readers.
    # The binary frequently permutes entity pointer slots.
    if fn is not None:
        sizes = [_const(getter, i-1) for i, op in enumerate(getter[1:], 1)
                 if op.startswith('call ') and _const(getter, i-1) is not None
                 and 8192 <= _const(getter, i-1) <= 0x100000]
        return f'{len(getter)//8}:{Counter(sizes).most_common(1)[0][0] if sizes else 0}'
    return None


def _full_geometry(module, body, installation, branches, fields, slots, component_ids, build):
    required = {'radius', 'position_x', 'position_y', 'angle'}
    if installation is None or not required <= fields.keys() or set(slots) != {'x', 'y'}:
        return {}
    before = body[installation:min(start for start, _ in sparse_switch(body)[1].values())]
    angle_at = only(i for i, op in enumerate(before) if op.startswith('f64.const ') and
                    math.isclose(float.fromhex(op.split()[1]), math.tau/65535, rel_tol=1e-12))
    radius, transform = (component_ids.get(name) for name in ('radius', 'transform'))
    if radius is None or transform is None or angle_at is None or radius == transform:
        return {}
    angle_getter = calls(branches[fields['angle']])[0]
    transform_load = module.functions[angle_getter][1]
    start = next((i for i in range(angle_at-1, max(1, angle_at-1000), -1)
                  if before[i] == transform_load and before[i+1].startswith('local.tee ')), None)
    if start is None:
        return {}
    pointer = before[start+1].replace('.tee ', '.get ')
    end = angle_at + 200
    wire_order = {}
    for name, offset in slots.items():
        wire_order[name] = only(i for i in range(start+1, min(end, len(before)))
                                if before[i] == f'f64.store offset={offset}' and
                                before[i-4:i-2] == (pointer, pointer) and before[i-1] == 'f64.promote_f32')
    wire_order['angle'] = angle_at
    wire_order['parent'] = only(i for i, _ in section_match(
        before[start:min(end, len(before))],
        ('i32.load8_u', 'i32.const 24', 'i32.shl', 'i32.or', None)) if
        before[start+i+4].startswith(('local.set ', 'local.tee ')))
    if wire_order['parent'] is not None:
        wire_order['parent'] += start
    radius_branch = branches[fields['radius']]
    raw_radius = only(memory_offset(op, 'f32.store') for op in radius_branch[-5:]
                      if memory_offset(op, 'f32.store') is not None)
    radius_getter = module.functions[calls(radius_branch)[0]]
    if raw_radius is None or len(radius_getter) < 2:
        return {}
    radius_store = only(i for i in range(30, start)
                        if memory_offset(before[i], 'f32.store') == raw_radius
                        and 'f32.load align=1' in before[i-33:i]
                        and 'f64.store offset=24' in before[i-90:i+42])
    if radius_store is None:
        return {}
    radius_start = next((i for i in range(radius_store-30, -1, -1)
                         if before[i] == radius_getter[1] and before[i+1].startswith('local.tee ')), None)
    # The radius may be the first component immediately after the installer call.
    if radius_start is None and radius_store > 90:
        return {}
    if radius_start is None:
        radius_start = 0
    flags = []
    for i in range(max(radius_start+1, radius_store-125), min(start, radius_store+70)):
        if (before[i].startswith('i32.store8 offset=') and
                before[i-4:i] == ('i32.load8_u', 'else', 'i32.const 0', 'end')):
            flags.append(i)
    wire_order.update(radius=radius_store, radius_flags=only(flags))
    if any(index is None for index in wire_order.values()):
        return {}
    types = dict(radius='f', radius_flags='B', parent='I', x='f', y='f', angle='H')
    components = sorted((radius, transform))
    mask = sum(1 << (value-1) for value in components)
    return dict(components=components, componentMask=mask, layout=build[:8] if build else None,
                acceptedMasks=[mask],
                members=[dict(name=name, type=types[name]) for name in sorted(wire_order, key=wire_order.get)])


def recognize_entities(module, world, catalog, build, rotation=0):
    if world is None:
        return {}, {}
    body = module.functions[world]
    dispatch, ranges = sparse_switch(body)
    header, installer, installation, _, components = _header(module, body)
    if not header:
        return {}, {'worldReader': world}
    installer_body = module.functions[installer]
    component_code = {identity: installer_body[start:end] for identity, (start, end) in components.items()}
    getters = {getter: key for key, branch in component_code.items()
               if (getter := component_getter(branch)) is not None}
    branches = {identity: body[start:end] for identity, (start, end) in ranges.items()}
    field_getters = {key: _getter(branch, getters) for key, branch in branches.items()}
    tag = only(_const(window, 0) for _, window in section_match(
        body[max(0, dispatch-240):dispatch], (None, 'i32.xor', None, 'i32.eqz'))
        if _const(window, 0) is not None and window[2].startswith('local.tee '))
    definitions = catalog['entities']
    fields, slots = _transform_roles(module, branches)
    direct_roles = {
        'camera_x', 'camera_y', 'health', 'shield', 'health_flags', 'name', 'name_metadata',
        'slot_index', 'slot_health', 'unix_seconds', 'monotonic_milliseconds',
        'attached_source', 'petal_owner',
    }
    fields.update(consumer_roles(module, world, branches, field_getters, tag))
    fields.update(_link_roles(module, branches, field_getters.get(fields.get('angle'))))
    if 'camera_x' in fields and 'camera_y' in fields:
        # The radius reader uses the same interpolation template as each axis.
        # Its different component and its use as one scalar distinguish it.
        radius = only(key for key, branch in branches.items() if key not in fields.values()
                      and field_getters[key] in getters and
                      branch[:1] == ('block (result f32)',) and 'f32.load align=1' in branch
                      and 'f64.store offset=24' in branch)
        if radius is not None:
            fields['radius'] = radius
    component_matches = match_roles(
        {name: examples for name, examples in catalog['components'].items() if name != 'attachment'},
        {key: component_signature(module, branch) for key, branch in component_code.items()},
        cutoff=0.90, margin=0.015)
    component_ids = _component_ids(component_matches, getters, fields, field_getters, definitions)
    witnesses = {key: describe(branch, _token_witness(module, branch, getters))
                 for key, branch in branches.items()}

    def eligible(name, identity):
        role = definitions[name].get('component')
        owner = component_ids.get(role)
        getter = field_getters[identity]
        return owner is None or getter is None or getters[getter] == owner

    choices = match_roles({name: row['examples'] for name, row in definitions.items()
                           if name not in fields and name not in direct_roles},
                          {key: row for key, row in witnesses.items() if key not in fields.values()},
                          cutoff=0.88, margin=0.018, eligible=eligible)
    fields.update(choices)
    named = {name: {'id': identity, 'type': _field_type(name, definitions[name], branches[identity])}
             for name, identity in fields.items()}
    component_ids = _component_ids(component_matches, getters, fields, field_getters, definitions)
    if 'attached_source' in fields and 'petal_owner' in fields:
        presence = _branch_presence(branches[fields['attached_source']])
        # This guard is shared by both sparse fields and the reference-pair
        # installer path. A separately installed attachment collection can
        # have a different ID even though its audited name is similar.
        if (key := only(key for key, branch in component_code.items()
                        if presence and _branch_presence(branch) == presence)) is not None:
            component_ids.setdefault('attachment', key)
    assigned = {row['id'] for row in named.values()}
    unnamed = _numeric_types(witnesses, branches, definitions, catalog['numericFields'], assigned, tag)
    geometry = _full_geometry(module, body, installation, branches, fields, slots, component_ids, build)
    full_readers = recognize_full(module, body, installation, component_code, component_ids,
                                  branches, fields, geometry, rotation, header['extended'])
    result = dict(entityHeader=header, entityFields=named, unnamedFieldTypes=unnamed,
                  entityComponents=component_ids, fullGeometry=geometry)
    if full_readers:
        result['fullComponentReaders'] = full_readers
    if tag is not None:
        result['tags'] = {'xor_mask': tag, 'end': tag}
    return result, {'worldReader': world, 'componentInstaller': installer,
                    'sparseDispatchInstruction': dispatch, 'sparseBranches': len(ranges)}
