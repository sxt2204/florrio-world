"""Find command writes and dispatcher branches, then match their payload readers."""

from collections import Counter, defaultdict
from difflib import SequenceMatcher

from .instructions import calls, immediate, only, section_match, switches
from .signatures import describe, match_roles, rank_roles, separated_choices

READER_PREFIX = {'notice': 130, 'lightning_arc': 186}


def server_cases(body):
    for index, labels, ranges in switches(body):
        if len(labels) < 64 or len(set(labels)) < 16 or body[index-1] != 'i32.sub':
            continue
        base = immediate(body[index-2], 'i32.const')
        if base is None or base < 0:
            continue
        counts = Counter(labels[:-1])
        cases = {opcode: ranges[label] for opcode, label in enumerate(labels[:-1], base)
                 if counts[label] == 1 and label != labels[-1] and label in ranges}
        return cases, ranges.get(labels[-1]), base
    return {}, None, None


def _transition_address(body, value):
    if (len(body) < 5 or body[0] != 'local.get 2' or not body[1].startswith('br_if ')
            or body[3:5] != (f'i32.const {value}', 'i32.store8')):
        return None
    return immediate(body[2], 'i32.const')


def _server_commands(module, dispatcher, catalog):
    body = module.functions.get(dispatcher, ())
    cases, default, base = server_cases(body)
    if not cases:
        return {}, {}, None, None
    branches = {opcode: body[start:end] for opcode, (start, end) in cases.items()}
    if default:
        branches[None] = body[slice(*default)]
    roles = {}
    close = only((key, address) for key, branch in branches.items() if len(branch) == 7
                 and (address := _transition_address(branch, 0)) is not None)
    if close:
        roles['warp_end'] = close[0]
        starts = [(key, branch) for key, branch in branches.items() if 16 < len(branch) <= 40
                  and _transition_address(branch, 1) == close[1]]
        if len(starts) == 1:
            # Zero is the local canonical opcode only when it actually reaches
            # the verified default transition branch.
            key = starts[0][0]
            if key is not None or base > 0:
                roles['warp_start'] = key if key is not None else 0
    positions = {key: describe(branch) for key, branch in branches.items()}
    choice = match_roles({name: row['examples'] for name, row in catalog.items()
                          if name not in ('warp_start', 'warp_end')},
                         positions, cutoff=0.87, margin=0.023)
    for name, length in READER_PREFIX.items():
        if name in choice or name not in catalog:
            continue
        samples = [{part: row[part][:length] for part in ('shape', 'detail')}
                   for row in catalog[name]['examples'] if len(row['shape']) >= length]
        candidates = {key: describe(branch[:length]) for key, branch in branches.items()
                      if key not in choice.values() and key is not None and len(branch) >= length}
        choice.update(match_roles({name: samples}, candidates, cutoff=0.91, margin=0.034))
    challenge_callback = None
    if 'passkey_challenge' in catalog and 'passkey_challenge' not in choice and 'passkey_unknown' in choice:
        blob_reader = next(iter(calls(branches[choice['passkey_unknown']])), None)
        callbacks = {(key, fn): describe(module.functions[fn])
                     for key, branch in branches.items() if key is not None and key not in choice.values()
                     if len(branch) < 180 and calls(branch)[:1] == [blob_reader]
                     for fn in calls(branch)[1:] if 1500 < len(module.functions.get(fn, ())) < 4000}
        extracted = match_roles({'passkey_challenge': catalog['passkey_challenge']['examples']},
                                callbacks, cutoff=0.80, margin=0.05)
        if 'passkey_challenge' in extracted:
            choice['passkey_challenge'], challenge_callback = extracted['passkey_challenge']
    payloads = {name: [] for name in roles}
    for name, key in choice.items():
        if key is None or 'payload' not in catalog[name]:
            continue
        roles[name] = key
        payloads[name] = catalog[name]['payload']
    return roles, payloads, branches.get(choice['profile']) if 'profile' in choice else None, challenge_callback


def _numeric_server_payloads(body, named, catalog):
    cases, _, _ = server_cases(body)
    branches = {opcode: body[slice(*bounds)] for opcode, bounds in cases.items()
                if opcode not in named.values()}
    candidates = {opcode: describe(branch) for opcode, branch in branches.items()}
    ranks = rank_roles({name: row['examples'] for name, row in catalog.items()}, candidates)
    stream_base = (None, None, 'i32.load', None, None, 'i32.load offset=4')
    reader = only((row[1].replace('.tee ', '.get '), row[3].replace('.set ', '.get '))
                  for _, row in section_match(body[:16], stream_base)
                  if (row[0].startswith('local.get ') and row[4] == row[0]
                      and row[1].startswith('local.tee ') and row[3].startswith('local.set ')))
    result = {}
    for opcode, branch in branches.items():
        if reader and (payload := _simple_server_payload(branch, *reader)) is not None:
            result[str(opcode)] = payload
            continue
        options = sorted(((scores.get(opcode, 0), name) for name, scores in ranks.items()), reverse=True)
        if not options:
            continue
        score, name = options[0]
        runner_up = options[1][0] if len(options) > 1 else 0
        if score >= 0.95 and score - runner_up >= 0.06:
            result[str(opcode)] = catalog[name]['payload']
    return result


def _simple_server_payload(branch, stream, base):
    # The dispatcher has aligned the record header. This path takes one bit
    # from the current byte and leaves the next header to align the cursor.
    packed = ('i32.add', 'i32.load8_u', None, stream, 'i32.const 1', 'i32.store offset=12',
              None, 'i32.const 1', 'i32.and', 'else', 'i32.const 0', 'end', 'i32.store8')
    for at, row in section_match(branch[:24], packed):
        if (at >= 1 and branch[at-1] == base and row[2].startswith('local.set ')
                and row[6] == row[2].replace('.set ', '.get ')
                and branch.count(stream) == branch.count(base) == 1):
            return ['packed_bool']
    # Each direct f32 read updates the stream cursor. Once the dispatcher
    # reuses its local for native state, it no longer denotes the stream.
    stream_writes = (stream.replace('.get ', '.set '), stream.replace('.get ', '.tee '))
    reused = next((i for i, op in enumerate(branch) if op in stream_writes), len(branch))
    prefix = branch[:reused]
    floats = (base, 'i32.add', 'f32.load align=1', None, stream, None, 'i32.store offset=8')
    reads = [i for i, _ in section_match(prefix, floats)]
    if len(reads) == 3 and prefix.count(base) == prefix.count(stream) == len(reads):
        return ['f'] * len(reads)
    return None


def client_write_sites(body):
    for index, instruction in enumerate(body):
        if instruction != 'i32.store8' or index < 6:
            continue
        value = immediate(body[index-1], 'i32.const')
        if value is None or not 0 <= value < 128 or not body[index-2].startswith(('local.get ', 'local.tee ')):
            continue
        before = body[max(0, index-23):index-1]
        if 'i32.store offset=24' not in before or 'i32.store offset=20' not in before:
            continue
        after = body[index+1:index+156]
        if not ('i32.store offset=16' in after or 'i64.store offset=12 align=4' in after):
            continue
        yield index-1, value


def client_windows(body, point):
    windows = {}
    for radius in (24, 52, 96):
        start = max(0, point-radius)
        block = list(body[start:point+radius+1])
        block[point-start] = 'command-opcode'
        windows[str(radius)] = describe(block)
    return windows


def _loadout_width(module, writers):
    """Count the regular sequence of descriptor writes in the loadout helper."""
    widths = set()
    for body, site in writers:
        for function in calls(body[site+2:site+24]):
            helper = module.functions.get(function, ())
            if len(helper) < 8 or helper[:2] != ('local.get 1', 'local.get 0'):
                continue
            descriptor = helper[2]
            if not descriptor.startswith('call '):
                continue
            count, tail = divmod(len(helper)-3, 5)
            if tail or count == 0:
                continue
            if all(helper[3+index*5:8+index*5] == (
                    'local.get 1', f'i32.const {2*(index+1)}', 'i32.add', 'local.get 0', descriptor)
                    for index in range(count)):
                widths.add(count + 1)
    return only(widths)


def _client_commands(module, catalog, world, dispatcher, challenge_callback):
    pool = {}
    for fn, body in module.functions.items():
        if 'i32.store offset=24' not in body or 'i32.store offset=20' not in body:
            continue
        for point, opcode in client_write_sites(body):
            pool[(fn, point, opcode)] = client_windows(body, point)
    ranks = {name: defaultdict(float) for name in catalog}
    for name, row in catalog.items():
        for key, observed in pool.items():
            fn, _, opcode = key
            if ((name == 'world_loaded' and fn != world) or
                    (name == 'initialize_reply' and fn != dispatcher)):
                continue
            # Cheap ordered-window agreement screens the whole module. The
            # smaller windows corroborate a match after nearby code movement.
            for example in row['examples']:
                score = 0.0
                for radius, weight in (('24', 0.15), ('52', 0.35), ('96', 0.50)):
                    a, b = example[radius], observed[radius]
                    width = min(len(a['shape']), len(b['shape']))
                    if width == 0:
                        continue
                    shape = sum(x == y for x, y in zip(a['shape'], b['shape'])) / width
                    detail = sum(x == y for x, y in zip(a['detail'], b['detail'])) / width
                    score += weight * (0.72 * shape + 0.28 * detail)
                ranks[name][opcode] = max(score, ranks[name][opcode])
    selected = separated_choices(ranks, cutoff=0.84, margin=0.025)
    # Before an empty initialization request, a state setup block executes.
    # The compiler may split it into another function or move the queue commit.
    # Compare the state setup separately and confirm the packet has one byte.
    for name in ('initialize', 'client_environment', 'passkey_challenge', 'fingerprint'):
        if name in selected or name not in catalog:
            continue
        scores = defaultdict(float)
        for (fn, point, opcode), windows in pool.items():
            if opcode in selected.values() or ranks[name].get(opcode, 0) < 0.20:
                continue
            if name == 'passkey_challenge' and fn != challenge_callback:
                continue
            body = module.functions[fn]
            if not catalog[name]['payload'] and not any(
                    window[0].startswith('local.get ') for _, window in section_match(
                        body[point+2:point+9], (None, 'i32.const 1', 'i32.store offset=16'))):
                continue
            for example in catalog[name]['examples']:
                old, new = example['96']['detail'], windows['96']['detail']
                a, b = old.index('command-opcode'), new.index('command-opcode')
                left = SequenceMatcher(None, old[max(0, a-96):a-20],
                                       new[max(0, b-96):b-20], autojunk=False).ratio()
                right = SequenceMatcher(None, old[a+1:a+90], new[b+1:b+90], autojunk=False).ratio()
                score = {'initialize': left, 'client_environment': (left + right) / 2,
                         'passkey_challenge': right,
                         'fingerprint': SequenceMatcher(None, example['96']['shape'],
                                                        windows['96']['shape'], autojunk=False).ratio()}[name]
                scores[opcode] = max(scores[opcode], score)
        cutoff = 0.86 if name == 'client_environment' else 0.90
        selected.update(separated_choices({name: scores}, cutoff, 0.08))
    payloads = {name: catalog[name]['payload'] for name in selected}
    if 'select_loadout' in selected:
        width = _loadout_width(module, ((module.functions[fn], site)
                                       for fn, site, opcode in pool
                                       if opcode == selected['select_loadout']))
        if width is None:
            payloads.pop('select_loadout')
        else:
            payloads['select_loadout'] = ['B'] + ['descriptor'] * width
    return selected, payloads


def _profile(module, branch):
    if not branch:
        return {}

    def extension_switch(body):
        # Former compilers branched past the explicit switch for the default.
        return only(index for index, labels, _ in switches(body)
                    if 14 < len(labels) < 28 and labels[:-1] == list(range(len(labels)-1))
                    and labels[-1] >= len(labels)-1)

    reader = only(fn for fn in calls(branch) if 4000 < len(module.functions.get(fn, ())) < 10000
                  and 'i32.load8_u' in module.functions[fn] and 'i64.store align=4' in module.functions[fn]
                  and extension_switch(module.functions[fn]) is not None)
    if reader is None:
        return {}
    body = module.functions[reader]
    version = only(value for _, window in section_match(body[:900], ('end', None, None, 'i32.ne', 'br_if 0'))
                   if window[1].startswith('local.get ') and
                   (value := immediate(window[2], 'i32.const')) is not None and 0 < value < 100)
    result = {'version': version} if version is not None else {}
    index = extension_switch(body)
    ranges = next(ranges for at, _, ranges in switches(body) if at == index)
    minimum = immediate(body[index-2], 'i32.const')
    if minimum is None or body[index-1] != 'i32.sub':
        return result
    tag = only(value for _, window in section_match(body[max(0,index-110):index],
                                                    (None, 'i32.xor', None, 'i32.eqz'))
               if (value := immediate(window[0], 'i32.const')) is not None and
               window[2].startswith('local.tee '))
    if tag is not None:
        result.update(tag_xor=tag, tag_end=tag)
    comparisons = Counter()
    for _, window in section_match(body[500:index], (None, 'i32.ne', 'br_if 0')):
        if (value := immediate(window[0], 'i32.const')) is not None and 64 < value < 16000:
            comparisons[value] += 1
    count = only(value for value, frequency in comparisons.items() if frequency == 2 and value > 255)
    if count is not None:
        result['inventory_count'] = count
    progress = only(value for _, window in section_match(body[500:index],
                    ('i32.const 1', 'i32.add', None, None, 'i32.ne', 'br_if 0'))
                    if window[2].startswith('local.tee ') and
                    (value := immediate(window[3], 'i32.const')) is not None and 64 < value <= 255)
    if progress is not None:
        result['progress_bytes'] = progress
    for label, (start, end) in ranges.items():
        branch = body[start:end]
        if len(branch) > 1200:
            continue
        padded_bits = [_width for _, window in section_match(
            branch, ('i32.const 0', None, None, 'i32.sub', None, 'drop'))
            if (_width := immediate(window[1], 'i32.const')) is not None and
            window[2].startswith('local.get ') and window[4].startswith('call ')]
        if 14 in padded_bits and 'i64.load offset=6 align=1' in branch:
            result.update(talents=label+minimum, talent_bytes=14)
        if 2 in padded_bits and 'i32.load16_u align=1' in branch:
            result['visited_maps'] = label+minimum
        for helper in set(calls(branch)):
            operations = module.functions.get(helper, ())
            widths = Counter(value for i, op in enumerate(operations[:-1])
                             if operations[i+1].startswith('call ') and
                             (value := immediate(op, 'i32.const')) is not None and 32 < value < 512)
            gallery = only(value for value, frequency in widths.items() if frequency >= 3)
            if 400 < len(operations) < 1400 and gallery is not None and 'i32.load8_u' in operations:
                result.update(gallery=label+minimum, gallery_species=gallery)
    return result


def recognize_commands(module, dispatch, world, catalog):
    dispatcher = dispatch.get('dispatcher')
    inbound, server_payloads, profile_branch, challenge_callback = _server_commands(
        module, dispatcher, catalog['server'])
    outbound, client_payloads = _client_commands(module, catalog['client'], world, dispatcher,
                                                 challenge_callback)
    body = module.functions.get(dispatcher, ())
    if 'initialize' in catalog['server'] and 'initialize' not in inbound and 'initialize_reply' in outbound:
        cases, default, base = server_cases(body)
        opcode = outbound['initialize_reply']
        if default and opcode not in cases and base is not None and (opcode < base or opcode >= base+64):
            if 'initialize' in match_roles({'initialize': catalog['server']['initialize']['examples']},
                                           {True: describe(body[slice(*default)])}, cutoff=0.92, margin=0):
                inbound['initialize'] = opcode
                server_payloads['initialize'] = catalog['server']['initialize']['payload']
    profile = _profile(module, profile_branch)
    if len(client_payloads.get('select_loadout', ())) > 1:
        profile['equipment_slots'] = len(client_payloads['select_loadout']) - 1
    return dict(clientCommands=outbound, clientPayloads=client_payloads,
                serverCommands=inbound, serverPayloads=server_payloads, profile=profile,
                unnamedServerPayloads=_numeric_server_payloads(body, inbound, catalog.get('numericServer', {})))
