import sys

SEGMENT, INFO, CUES, POINT = 0x18538067, 0x1549A966, 0x1C53BB6B, 0xBB
TIME, LENGTH, CHECKSUM = 0xB3, 0x4489, 0xBF
VOID = b'\xec'


def number(data, at, keeps_marker):
    size = 9 - data[at].bit_length()
    value = int.from_bytes(data[at:at + size], 'big')
    return value if keeps_marker else value & ((1 << 7 * size) - 1), at + size


def elements(data, at, end):
    while at < end:
        name, after = number(data, at, True)
        size, body = number(data, after, False)
        yield name, at, body, min(body + size, end)
        at = body + size


def blank(size):
    if size < 9:
        return VOID + bytes([0x80 | size - 2]) + bytes(size - 2)
    return VOID + (1 << 56 | size - 9).to_bytes(8, 'big') + bytes(size - 9)


def shorten_index(data, body, end, last_ms, step_ms):
    kept = b''
    for name, at, inside, after in elements(data, body, end):
        times = [int.from_bytes(data[start:stop], 'big')
            for part, _, start, stop in elements(data, inside, after) if part == TIME]
        if name == POINT and times[0] <= last_ms and times[0] % step_ms < 100:
            kept += data[at:after]
    data[body:end] = kept + blank(end - body - len(kept))


def forget_length(data, body, end):
    for name, at, _, after in elements(data, body, end):
        if name in (LENGTH, CHECKSUM):
            data[at:after] = blank(after - at)


def main(source, target, last_ms, step_ms, length):
    data = bytearray(open(source, 'rb').read())
    top = next(part for part in elements(data, 0, len(data)) if part[0] == SEGMENT)
    for name, _, body, end in list(elements(data, top[2], top[3])):
        if name == CUES:
            shorten_index(data, body, end, int(last_ms), int(step_ms))
        if name == INFO and length == 'no-length':
            forget_length(data, body, end)
    open(target, 'wb').write(data)


main(*sys.argv[1:])
