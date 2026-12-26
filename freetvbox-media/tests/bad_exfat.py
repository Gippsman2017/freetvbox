import struct
import subprocess
import sys

KIND, IMAGE, SIZE = sys.argv[1], sys.argv[2], int(sys.argv[3])
FOLDER, FILE = 0x10, 0x20
END = 0xffffffff


def checksum(entries):
    total = 0
    for at, byte in enumerate(entries):
        if at not in (2, 3):
            total = ((total << 15 | total >> 1) + byte) & 0xffff
    return total


def entry_set(name, kind, cluster, length):
    units = name.encode('utf-16-le')
    names = [units[at:at + 30] for at in range(0, len(units), 30)]
    main = bytearray(32)
    main[0], main[1] = 0x85, 1 + len(names)
    struct.pack_into('<H', main, 4, kind)
    for at in (8, 12, 16):
        struct.pack_into('<I', main, at, 46 << 25 | 12 << 21 | 23 << 16)
    stream = bytearray(32)
    stream[0], stream[1], stream[3] = 0xc0, 1, len(name)
    struct.pack_into('<QIIQ', stream, 8, length, 0, cluster, length)
    entries = main + stream
    for part in names:
        entries += bytes((0xc1, 0)) + part.ljust(30, b'\0')
    struct.pack_into('<H', entries, 2, checksum(entries))
    return entries


with open(IMAGE, 'wb') as image:
    image.truncate(SIZE)
subprocess.run(['mkfs.exfat', '-c', '4096', IMAGE], check=True, stdout=subprocess.DEVNULL)
with open(IMAGE, 'r+b') as image:
    boot = image.read(512)
    table, _, heap, clusters, root = struct.unpack_from('<IIIII', boot, 80)
    sector = 1 << boot[108]
    cluster = sector << boot[109]
    middle = clusters // 2

    def chain(at, following):
        image.seek(table * sector + at * 4)
        image.write(struct.pack(f'<{len(following)}I', *following))

    if KIND == 'slow-root':
        links = 60000
        chain(root, [middle])
        chain(middle, [middle + at + 1 for at in range(links - 1)] + [END])
    if KIND == 'endless-games':
        chain(middle, [middle])
        image.seek(heap * sector + (root - 2) * cluster)
        folder = bytearray(image.read(cluster))
        at = next(i for i in range(0, cluster, 32) if not folder[i])
        added = entry_set('Games', FOLDER, middle, clusters * cluster) + entry_set('ok.bin', FILE, 0, 0)
        folder[at:at + len(added)] = added
        image.seek(heap * sector + (root - 2) * cluster)
        image.write(folder)
