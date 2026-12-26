import sys

import numpy as np
from scipy.signal import butter, sosfilt

from band import Band
from render import LEAD_IN, loudness, mix
from sampler import RATE, hertz
from scores import FIRST_LETTER_UP, HITS, SCENES, play, words_of

LETTERS = ('C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B')


def main(samples):
    for scene in SCENES:
        band = Band(samples)
        play(band, scene)
        print(scene)
        unmarked(band, HITS[scene])
        density(band, words_of(scene))
        tuning(band)
        clashes(band)
        sound, _ = mix(band)
        balance(sound)
        shape(sound)


def unmarked(band, hits):
    starts = [event[0] for track in band.tracks.values() for event in track.events]
    for at, name in hits:
        nearest = min(starts, key=lambda start: abs(start - at))
        if abs(nearest - at) > 5:
            print(f'  no note at {at} ({name}); the nearest is at {nearest:.0f}')


def density(band, words):
    ending = words + FIRST_LETTER_UP
    for part, low, high in (('scene', 0, ending - 20), ('ending', ending - 20, ending + 1200)):
        starts = set()
        busy = np.zeros(int(high - low))
        for name, track in band.tracks.items():
            sounding = np.zeros(int(high - low), bool)
            for at, _, _, length in track.events:
                if low <= at < high:
                    starts.add((name.split('-')[0], round(at / 30)))
                begin, end = at - low, at + track.heard(at, length) - low
                sounding[max(0, int(begin)):max(0, int(end))] = True
            busy += sounding
        used = busy[busy > 0]
        print(f'  {part}: {len(starts) / (high - low) * 1000:.1f} notes a second, '
              f'{used.mean():.1f} instruments at once, at most {busy.max():.0f}')


def tuning(band):
    worst = []
    for name, track in band.tracks.items():
        for number in sorted({event[1] for event in track.events if event[1] is not None}):
            sound, attack = track.instrument.play(number, 0.9, 0.3, 0.05)
            part = sound[attack + 960:attack + 960 + 9600].mean(axis=1)
            by_wave = wave_cents(part, number)
            by_tone = tone_cents(part, number)
            least = min((by_wave, by_tone), key=abs)
            worst.append((abs(least), f'{name} {LETTERS[number % 12]}{number // 12 - 1} '
                                      f'{by_wave:+.0f}/{by_tone:+.0f} cents'))
    worst.sort(reverse=True)
    print('  tuning, worst:', '; '.join(text for _, text in worst[:7]))


def wave_cents(part, number):
    turns = 5
    spans = np.linspace(-0.6, 0.6, 241)
    scores = []
    for span in spans:
        lag = turns * RATE / hertz(number + span)
        whole = int(lag)
        share = lag - whole
        moved = part[whole:-1] * (1 - share) + part[whole + 1:] * share
        still = part[:len(moved)]
        scores.append((moved * still).sum() / np.sqrt((moved ** 2).sum() * (still ** 2).sum()))
    return 100 * spans[int(np.argmax(scores))]


def tone_cents(part, number):
    size = 1 << 19
    power = np.abs(np.fft.rfft(part * np.hanning(len(part)), size)) ** 2
    low, high = (round(hertz(number + edge) * size / RATE) for edge in (-0.9, 0.9))
    place = low + int(np.argmax(power[low:high]))
    return 1200 * np.log2(place * RATE / size / hertz(number))


def clashes(band):
    notes = [(at, at + track.heard(at, length), number, name) for name, track in band.tracks.items()
             for at, number, strength, length in track.events
             if number is not None and strength > 0.3]
    seen = set()
    for a in notes:
        for b in notes:
            shared = min(a[1], b[1]) - max(a[0], b[0])
            if shared > 40 and (a[2] - b[2]) % 12 == 1:
                key = (round(max(a[0], b[0])), LETTERS[a[2] % 12], LETTERS[b[2] % 12])
                if key not in seen:
                    seen.add(key)
                    print(f'  semitone at {key[0]} ms for {shared:.0f} ms: '
                          f'{a[3]} {key[1]} with {b[3]} {key[2]}')


def balance(sound):
    total = (sound ** 2).sum()
    parts = []
    for low, high in ((50, 150), (150, 400), (400, 1000), (1000, 2500), (2500, 6000),
                      (6000, 16000)):
        band = sosfilt(butter(4, (low, high), 'bandpass', fs=RATE, output='sos'), sound, axis=0)
        parts.append(f'{low}-{high}: {10 * np.log10((band ** 2).sum() / total):.0f} dB')
    print('  balance', ', '.join(parts))


def shape(sound):
    levels = []
    for start in range(0, 5000, 250):
        part = sound[LEAD_IN + start * 48:LEAD_IN + (start + 250) * 48]
        levels.append(f'{20 * np.log10(np.sqrt((part ** 2).mean()) + 1e-6):.0f}')
    print('  level each 250 ms:', ' '.join(levels))
    crest = 20 * np.log10(np.abs(sound).max() / np.sqrt((sound ** 2).mean()))
    jumps = np.abs(np.diff(sound[:, 0])).max()
    print(f'  {loudness(sound):.1f} LUFS, crest {crest:.0f} dB, largest step {jumps:.2f}, '
          f'last sample {np.abs(sound[-1]).max():.6f}')


if __name__ == '__main__':
    main(sys.argv[1])
