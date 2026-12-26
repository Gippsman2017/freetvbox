import sys

import numpy as np
import soundfile
from scipy.signal import butter, sosfilt

from sampler import RATE

EDGES = (60, 160, *(round(260 * 2 ** (n / 3)) for n in range(15)), 9000, 14000)
STEP = 48


def rises(sound):
    mono = sound.mean(axis=1) if sound.ndim > 1 else sound
    total = 0
    for low, high in zip(EDGES, EDGES[1:]):
        band = sosfilt(butter(2, (low, high), 'bandpass', fs=RATE, output='sos'), mono)
        power = band ** 2
        frames = len(power) // STEP
        level = power[:frames * STEP].reshape(frames, STEP).mean(axis=1)
        width = 12 if low < 400 else 5
        level = np.convolve(level, np.ones(width) / width)[:frames]
        loud = 10 * np.log10(level + level.max() * 1e-4 + 1e-12)
        gap = 10
        growth = np.maximum(0, loud[gap:] - loud[:-gap])
        total = total + np.concatenate([np.zeros(gap), growth])
    return total


def onsets(sound, least=0.05):
    curve = rises(sound)
    curve = np.convolve(curve, np.hanning(7) / np.hanning(7).sum(), 'same')
    floor = curve.max() * least
    peaks = [i for i in range(8, len(curve) - 8)
             if curve[i] > floor and curve[i] == curve[i - 8:i + 9].max()]
    found = []
    for peak in peaks:
        half = curve[peak] * 0.5
        start = peak
        while start > 0 and curve[start - 1] > half and peak - start < 30:
            start -= 1
        found.append((start, curve[peak]))
    return found


def compare(sound, hits, offset_ms=0):
    found = onsets(sound)
    rows = []
    for at, name in hits:
        near = [(abs(place - offset_ms - at), place - offset_ms, size) for place, size in found
                if abs(place - offset_ms - at) <= 60]
        rows.append((at, name, min(near)[1] if near else None, min(near)[2] if near else 0))
    return rows


if __name__ == '__main__':
    from scores import HITS
    for path in sys.argv[2:]:
        sound, _ = soundfile.read(path, always_2d=True)
        scene = path.split('/')[-1].rsplit('.', 1)[0]
        print(path)
        for at, name, heard, size in compare(sound, HITS[scene], float(sys.argv[1])):
            gap = '    none' if heard is None else f'{heard - at:+8.0f}'
            print(f'  {at:5} {gap} {size:6.1f}  {name}')
