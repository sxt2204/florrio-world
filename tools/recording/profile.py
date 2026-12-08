"""Read the reviewed account profile prefix and length-bounded extensions."""

if __package__:
    from .protocol import DecodeError, Reader
else:
    from protocol import DecodeError, Reader


def _signed(value):
    return (value >> 1) ^ -(value & 1)


def _gallery(data, expected_species):
    reader = Reader(data)
    count = reader.varuint()
    if count != expected_species:
        raise DecodeError(f'unexpected gallery species count {count}')
    masks = reader.take(count)
    counts = {str(species * 8 + rarity): reader.varuint64()
              for species, mask in enumerate(masks)
              for rarity in range(8) if mask & (1 << rarity)}
    if reader.offset != len(data):
        raise DecodeError(f'gallery has trailing bytes at byte {reader.offset}')
    return counts


def read_profile(data, spec):
    reader = Reader(data)
    result = {'complete': False}
    try:
        version = reader.varuint()
        result['version'] = version
        layout = spec.profile
        if version != layout.get('version') or version != 12:
            raise DecodeError(f'unsupported profile version {version}')
        needed = ('inventory_count', 'progress_bytes', 'tag_xor')
        if any(name not in layout for name in needed):
            raise DecodeError('profile widths or extension tag are unavailable')
        reader.cstring_bytes()  # Account identifier.
        reader.cstring_bytes()  # Support PIN.
        result['nickname'] = reader.string()
        if reader.number('B') & 1:
            # The optional prefix changes how the following packed flags align.
            raise DecodeError('unreviewed optional profile prefix')
        result['prefixValue'] = _signed(reader.varuint64())
        result['experience'] = _signed(reader.varuint64())
        result['inventory'] = {str(index): value for index in range(layout['inventory_count'])
                               if (value := reader.varuint())}
        result['progressHex'] = reader.take(layout['progress_bytes']).hex()
        result['flags'] = reader.number('B')
        result['hasPasskey'] = bool(result['flags'] & 8)
        result['progressValue'] = _signed(reader.varuint64())
        result['reservedValue'] = reader.varuint()
        result['extensions'] = []
        extension = 0
        while delta := reader.varuint() ^ layout['tag_xor']:
            extension += delta
            length = reader.varuint()
            offset = reader.offset
            payload = reader.take(length)
            row = {'id': extension, 'offset': offset, 'byteLength': length}
            if extension == layout.get('talents') and length == layout.get('talent_bytes'):
                row.update(name='talents', value=payload.hex())
            elif extension == layout.get('visited_maps') and length == 2:
                row.update(name='visited_maps', value=int.from_bytes(payload, 'little'))
            elif extension == layout.get('gallery') and 'gallery_species' in layout:
                try:
                    row.update(name='gallery', value=_gallery(payload, layout['gallery_species']))
                except DecodeError as error:
                    row.update(name='gallery', error=str(error))
            result['extensions'].append(row)
        result['complete'] = reader.offset == len(data)
    except DecodeError as error:
        result['error'] = str(error)
    result['endOffset'] = reader.offset
    return result
