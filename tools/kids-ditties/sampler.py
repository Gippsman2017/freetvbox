import re
from fractions import Fraction
from pathlib import Path

import numpy as np
import soundfile
from scipy.signal import resample_poly

RATE = 48000
NAMES = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9,
         'A#': 10, 'B': 11}
ATTACK_SHARE = 0.4
FADE_IN = 48


def midi(name):
    letter, octave = re.fullmatch(r'([A-G]#?)(-?\d)', name).groups()
    return NAMES[letter] + 12 * (int(octave) + 1)


def hertz(number):
    return 440 * 2 ** ((number - 69) / 12)


class Sample:
    def __init__(self, path, named, layer):
        audio, rate = soundfile.read(path, always_2d=True, dtype='float64')
        audio = audio[:rate * 6, :2]
        if audio.shape[1] == 1:
            audio = np.repeat(audio, 2, axis=1)
        if rate != RATE:
            ratio = Fraction(RATE, rate)
            audio = resample_poly(audio, ratio.numerator, ratio.denominator, axis=0)
        audio = audio - audio.mean(axis=0)
        self.path = path
        self.layer = layer
        mono = np.abs(audio).max(axis=1)
        steps = mono[:len(mono) // 48 * 48].reshape(-1, 48).max(axis=1)
        first = int(np.argmax(steps > steps.max() * 0.1))
        self.peak = steps[first:first + 200].max()
        strike = int(np.argmax(steps > self.peak * ATTACK_SHARE))
        quiet = np.nonzero(steps[:strike + 1] < self.peak * 0.02)[0]
        begins = int(quiet[-1]) if len(quiet) else 0
        begins = max(begins, strike - 60)
        self.attack = (strike - begins) * 48
        self.audio = audio[begins * 48:] / self.peak
        self.note = named


class Instrument:
    def __init__(self, folder, pattern, layers=None, octave=0, tuned=True, partials=3):
        self.samples = []
        self.turn = {}
        self.cache = {}
        self.layers = layers or {}
        for path in sorted(Path(folder).glob('*.wav')):
            found = re.search(pattern, path.name)
            if not found:
                continue
            parts = found.groupdict()
            layer = parts.get('layer') or ''
            if self.layers and layer not in self.layers:
                continue
            named = midi(parts['note']) + octave if tuned else 0
            sample = Sample(path, named, layer)
            if tuned:
                sample.note = named + self.semitones_off(sample, named, partials)
            self.samples.append(sample)
        if not self.samples:
            raise SystemExit(f'no samples: {folder} {pattern}')

    @staticmethod
    def semitones_off(sample, named, partials):
        start = sample.attack + int(0.02 * RATE)
        seconds = 0.12 if len(sample.audio) < 0.66 * RATE else 0.25
        mono = sample.audio[start:start + int(seconds * RATE)].mean(axis=1)
        if len(mono) < 1024:
            return 0
        size = 1 << 19
        power = np.abs(np.fft.rfft(mono * np.hanning(len(mono)), size)) ** 2
        found = []
        for n in range(1, partials + 1):
            low, high = (round(hertz(named + edge) * n * size / RATE) for edge in (-0.6, 0.6))
            place = low + int(np.argmax(power[low:high]))
            found.append((12 * np.log2(place * RATE / size / hertz(named) / n), power[place]))
        return sum(off * weight for off, weight in found) / sum(weight for _, weight in found)

    def pick(self, note, strength):
        layer = None
        if self.layers:
            layer = next((name for name, top in self.layers.items() if strength <= top),
                         list(self.layers)[-1])
        choices = [s for s in self.samples if layer is None or s.layer == layer]
        if note is not None:
            nearest = min(abs(s.note - note) for s in choices)
            choices = [s for s in choices if abs(s.note - note) < nearest + 0.5]
        key = (note, layer)
        self.turn[key] = self.turn.get(key, -1) + 1
        return choices[self.turn[key] % len(choices)]

    def play(self, note, strength, seconds, release):
        sample = self.pick(note, strength)
        ratio = 1 if note is None else 2 ** ((note - sample.note) / 12)
        key = (sample.path, round(ratio, 5))
        if key not in self.cache:
            step = Fraction(1 / ratio).limit_denominator(400)
            self.cache[key] = (sample.audio if ratio == 1 else
                               resample_poly(sample.audio, step.numerator, step.denominator, axis=0))
        sound = self.cache[key]
        attack = int(sample.attack / ratio)
        held = attack + int(seconds * RATE)
        fade = int(release * RATE)
        sound = sound[:held + fade].copy()
        if len(sound) > held:
            left = len(sound) - held
            sound[held:] *= np.cos(np.linspace(0, np.pi / 2, left))[:, None] ** 2
        else:
            tail = min(480, len(sound))
            sound[-tail:] *= np.linspace(1, 0, tail)[:, None]
        sound[:FADE_IN] *= np.linspace(0, 1, FADE_IN)[:, None]
        return sound * strength ** 1.4, attack
