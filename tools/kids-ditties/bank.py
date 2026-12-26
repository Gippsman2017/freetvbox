import struct
import sys

import numpy as np
import soundfile

from render import LEAD_IN
from sampler import RATE
from scores import SCENES

PEAK = 0.25
QUIET = 10 ** (-62 / 20)
FADE = RATE // 10
HEADER_BYTES = 12
ENTRY_BYTES = 32
NAME_BYTES = 24
VERSION = 1
LARGEST_INDEX = 88
INDEX_STEPS = (-1, -1, -1, -1, 2, 4, 6, 8)
STEPS = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
    494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
    2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
    10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767)


def main(sounds, path):
    clips = {scene: mono(f'{sounds}/{scene}.wav') for scene in SCENES}
    gain = PEAK / max(np.abs(clip).max() for clip in clips.values())
    names, data, entries = list(clips), [], []
    offset = HEADER_BYTES + ENTRY_BYTES * len(names)
    for name in names:
        samples = np.round(trimmed(clips[name] * gain) * 32767).astype(int)
        encoded, heard = encode(samples)
        entries.append(struct.pack(f'<{NAME_BYTES}sII', name.encode(), offset, len(samples)))
        data.append(encoded)
        offset += len(encoded)
        print(f'{name}: {len(samples) / RATE:.2f} s, {len(encoded) / 1000:.0f} KB, '
              f'noise {noise(samples, heard):.0f} dB')
    with open(path, 'wb') as bank:
        bank.write(struct.pack('<4sHHI', b'FTSB', VERSION, len(names), RATE))
        bank.write(b''.join(entries + data))
    print(f'{path}: {offset / 1e6:.2f} MB')


def mono(path):
    sound, _ = soundfile.read(path, always_2d=True)
    return sound[LEAD_IN:].mean(axis=1)


def trimmed(clip):
    loud = np.nonzero(np.abs(clip) > QUIET * PEAK)[0]
    clip = clip[:min(len(clip), loud[-1] + FADE)].copy()
    clip[-FADE:] *= np.linspace(1, 0, FADE) ** 2
    return clip


def encode(samples):
    predicted, index = int(samples[0]), 0
    codes, heard = [], [predicted]
    for sample in samples[1:]:
        code = nearest_code(int(sample) - predicted, STEPS[index])
        predicted = max(-32768, min(32767, predicted + change(code, STEPS[index])))
        index = max(0, min(LARGEST_INDEX, index + INDEX_STEPS[code & 7]))
        codes.append(code)
        heard.append(predicted)
    codes += [0] * (len(codes) % 2)
    packed = bytes(low | high << 4 for low, high in zip(codes[::2], codes[1::2]))
    head = struct.pack('<hH', int(samples[0]), 0)
    return head + packed + bytes(len(samples) // 2 - len(packed)), np.array(heard)


def nearest_code(gap, step):
    code = 8 if gap < 0 else 0
    left = abs(gap)
    for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
        if left >= part:
            code |= bit
            left -= part
    return code


def change(code, step):
    size = step >> 3
    for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
        if code & bit:
            size += part
    return -size if code & 8 else size


def noise(samples, heard):
    return 20 * np.log10(np.sqrt(((heard - samples) ** 2).mean() / (samples ** 2.0).mean()))


if __name__ == '__main__':
    main(*sys.argv[1:3])
