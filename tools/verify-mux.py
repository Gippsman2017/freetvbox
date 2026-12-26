import concurrent.futures
import sys

from muxstream import open_mux

FREQUENCIES = [177500000, 184500000, 191625000, 219500000, 226500000]


def fetch(frequency, tuner, seconds=4, limit=6_000_000):
    data = bytearray()
    try:
        with open_mux(frequency, tuner) as stream:
            while len(data) < limit:
                chunk = stream.read1(65536)
                if not chunk:
                    break
                data += chunk
    except Exception as error:
        return bytes(data), str(error)
    return bytes(data), None


def services(data):
    names = set()
    for i in range(len(data) // 188):
        p = data[i * 188:(i + 1) * 188]
        if p[0] != 0x47 or (((p[1] & 0x1f) << 8) | p[2]) != 0x11 or not p[1] & 0x40:
            continue
        s = p[5 + p[4]:]
        if not s or s[0] != 0x42:
            continue
        j, end = 11, min(3 + (((s[1] & 0x0f) << 8) | s[2]) - 4, len(s))
        try:
            while j + 5 <= end:
                dl = ((s[j + 3] & 0x0f) << 8) | s[j + 4]
                k = j + 5
                while k < j + 5 + dl:
                    if s[k] == 0x48:
                        pl = s[k + 3]
                        sl = s[k + 4 + pl]
                        names.add(s[k + 5 + pl:k + 5 + pl + sl].decode('latin1'))
                    k += 2 + s[k + 1]
                j += 5 + dl
        except IndexError:
            pass
    return names


def label(names):
    for key in ('Seven', '7 Sydney', 'SBS', '9HD', 'ABC', '10'):
        for n in sorted(names):
            if n.startswith(key) or key in n:
                return key
    return '?'


def check(frequency, tuner):
    data, error = fetch(frequency, tuner)
    names = services(data)
    return frequency, tuner, len(data), label(names), error


mode = sys.argv[1] if len(sys.argv) > 1 else 'serial'
if mode == 'serial':
    for tuner in (1, 2, 3, 4):
        for frequency in FREQUENCIES:
            print('SERIAL', *check(frequency, tuner), flush=True)
else:
    rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    for r in range(rounds):
        picks = [FREQUENCIES[(r + i) % len(FREQUENCIES)] for i in range(4)]
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for result in pool.map(lambda f: check(f, None), picks):
                print('PARALLEL', r, *result, flush=True)
