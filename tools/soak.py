import collections
import concurrent.futures
import sys
import time

from muxstream import open_mux

SECONDS = int(sys.argv[1]) if len(sys.argv) > 1 else 600
FREQUENCIES = [int(f) for f in sys.argv[2:]] or [177500000, 184500000, 191625000, 226500000]


def soak(frequency):
    last = {}
    errors = collections.Counter()
    error_seconds = collections.Counter()
    total = packets = bad_sync = 0
    pending = b''
    started = time.time()
    with open_mux(frequency) as response:
        while time.time() - started < SECONDS:
            chunk = response.read1(188 * 700)
            if not chunk:
                return frequency, 'EOF', total, packets, bad_sync, sum(errors.values()), round(time.time() - started)
            total += len(chunk)
            data = pending + chunk
            usable = len(data) - len(data) % 188
            pending = data[usable:]
            for at in range(0, usable, 188):
                packets += 1
                if data[at] != 0x47:
                    bad_sync += 1
                    continue
                pid = ((data[at + 1] & 0x1f) << 8) | data[at + 2]
                if pid == 0x1fff or not data[at + 3] & 0x10:
                    continue
                counter = data[at + 3] & 0x0f
                if pid in last and counter != (last[pid] + 1) & 0x0f and counter != last[pid]:
                    errors[pid] += 1
                    error_seconds[int(time.time() - started)] += 1
                last[pid] = counter
    if error_seconds:
        timeline = ' '.join(f'{second}s:{count}' for second, count in sorted(error_seconds.items()))
        print(f'TIMELINE {frequency} {timeline}', flush=True)
    return frequency, 'OK', total, packets, bad_sync, sum(errors.values()), round(time.time() - started)


with concurrent.futures.ThreadPoolExecutor(len(FREQUENCIES)) as pool:
    for result in pool.map(soak, FREQUENCIES):
        frequency, state, total, packets, bad_sync, cc_errors, seconds = result
        print(f'SOAK {frequency} {state} MB={total / 1e6:.0f} MBIT/S={total * 8 / 1e6 / max(seconds, 1):.1f} '
              f'PACKETS={packets} BAD_SYNC={bad_sync} CC_ERRORS={cc_errors} SECONDS={seconds}', flush=True)
