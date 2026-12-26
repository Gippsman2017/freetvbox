import struct
import sys

IMAGE, NAME, SIZE = sys.argv[1], sys.argv[2], int(sys.argv[3])
ENTRY = 32
CONTIGUOUS = 2


def checksum(entries):
    total = 0
    for at, byte in enumerate(entries):
        if at not in (2, 3):
            total = ((total << 15 | total >> 1) + byte) & 0xffff
    return total


with open(IMAGE, 'r+b') as image:
    start = image.read(64 * 1024 * 1024)
    first = start.index(NAME.encode('utf-16-le')) - 2 - 2 * ENTRY
    entries = bytearray(start[first:first + (start[first + 1] + 1) * ENTRY])
    assert entries[0] == 0x85 and entries[ENTRY] == 0xc0 and entries[ENTRY + 1] & CONTIGUOUS
    entries[ENTRY + 24:ENTRY + 32] = struct.pack('<Q', SIZE)
    entries[2:4] = struct.pack('<H', checksum(entries))
    image.seek(first)
    image.write(entries)
