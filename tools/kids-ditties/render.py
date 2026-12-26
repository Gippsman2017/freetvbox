import sys
from pathlib import Path

import numpy as np
import soundfile
from scipy.signal import butter, fftconvolve, sosfilt, sosfiltfilt

from band import Band
from sampler import RATE
from scores import SCENES, play

LEAD_IN = RATE // 2
LENGTH = 6 * RATE
ROOM_SECONDS = 0.8
TARGET_LUFS = -18
CEILING = 0.7


def main(samples, out):
    Path(out).mkdir(parents=True, exist_ok=True)
    for scene in SCENES:
        band = Band(samples)
        play(band, scene)
        sound, stems = mix(band)
        level = loudness(sum(stems.values()))
        parts = ', '.join(f'{stem} {loudness(audio) - level:.0f}' for stem, audio in stems.items())
        print(f'{scene}: {loudness(sound):.1f} LUFS, peak {np.abs(sound).max():.2f} ({parts} LU)')
        soundfile.write(f'{out}/{scene}.wav', sound, RATE, subtype='PCM_24')


def mix(band):
    frames = LEAD_IN + LENGTH
    room = room_echo()
    stems = {}
    dry = np.zeros((frames, 2))
    thin = butter(2, 280, 'highpass', fs=RATE, output='sos')
    wet = np.zeros((frames, 2))
    for name, track in band.tracks.items():
        stem = track.render(frames, LEAD_IN)
        if not stem.any():
            continue
        stems[name] = stem
        dry += stem
        wet += stem * track.room
    echo = np.stack([fftconvolve(sosfilt(thin, wet[:, side]), room[:, side])[:frames] for side in (0, 1)], axis=1)
    sound = dry + echo
    sound = sosfilt(butter(2, 55, 'highpass', fs=RATE, output='sos'), sound, axis=0)
    sound = sound + 0.35 * sosfilt(butter(1, 3500, 'highpass', fs=RATE, output='sos'), sound, axis=0)
    sound = sound * 10 ** ((TARGET_LUFS - loudness(sound)) / 20)
    sound = limit(sound)
    return ending(sound), stems


def room_echo():
    chance = np.random.default_rng(7)
    frames = int(ROOM_SECONDS * RATE)
    seconds = np.arange(frames) / RATE
    noise = chance.standard_normal((frames, 2))
    bands = ((200, 1200, 0.62, 1.0), (1200, 4000, 0.5, 0.8), (4000, 9000, 0.3, 0.45))
    tail = np.zeros((frames, 2))
    for low, high, fall, gain in bands:
        part = sosfilt(butter(2, (low, high), 'bandpass', fs=RATE, output='sos'), noise, axis=0)
        tail += part * gain * np.exp(-6.9 * seconds / fall)[:, None]
    build = np.clip((seconds - 0.012) / 0.02, 0, 1)
    tail *= build[:, None]
    tail /= np.sqrt((tail ** 2).sum(axis=0))
    early = np.zeros((frames, 2))
    for ms, left, right in ((7, 0.35, 0.2), (11, 0.18, 0.34), (17, 0.27, 0.2), (23, 0.16, 0.24),
                            (31, 0.14, 0.12)):
        early[int(ms * RATE / 1000)] = (left, right)
    soft = butter(1, 6000, fs=RATE, output='sos')
    return tail * 0.8 + sosfilt(soft, early, axis=0)


def limit(sound):
    reach = 240
    peaks = np.abs(sound).max(axis=1)
    padded = np.pad(peaks, reach, mode='edge')
    windows = np.lib.stride_tricks.sliding_window_view(padded, 2 * reach + 1)
    most = np.concatenate([part.max(axis=1) for part in np.array_split(windows, 200)])
    gain = np.minimum(1, CEILING / np.maximum(most, 1e-9))
    smooth = butter(1, 60, fs=RATE, output='sos')
    eased = np.minimum(gain, sosfiltfilt(smooth, gain))
    return np.clip(sound * eased[:, None], -CEILING, CEILING)


def ending(sound):
    fade = int(0.4 * RATE)
    sound = sound.copy()
    sound[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
    return sound


def loudness(sound):
    shelf = weighting(sound)
    size, hop = int(0.4 * RATE), int(0.1 * RATE)
    powers = np.array([(shelf[i:i + size] ** 2).mean(axis=0).sum()
                       for i in range(0, len(shelf) - size, hop)])
    levels = -0.691 + 10 * np.log10(np.maximum(powers, 1e-12))
    kept = powers[levels > -70]
    if not len(kept):
        return -99
    gate = -0.691 + 10 * np.log10(kept.mean()) - 10
    return -0.691 + 10 * np.log10(powers[(levels > gate) & (levels > -70)].mean())


def weighting(sound):
    high = np.array([[1.53512485958697, -2.69169618940638, 1.19839281085285, 1,
                      -1.69065929318241, 0.73248077421585]])
    low = np.array([[1, -2, 1, 1, -1.99004745483398, 0.99007225036621]])
    return sosfilt(low, sosfilt(high, sound, axis=0), axis=0)


if __name__ == '__main__':
    main(*sys.argv[1:3])
