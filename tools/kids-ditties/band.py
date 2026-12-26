from pathlib import Path

import numpy as np

from sampler import RATE, Instrument, midi

STRUCK = 'VCSL/Idiophones/Struck Idiophones'
OCARINA = 'VCSL/Aerophones/Edge-blown Aerophones/Ocarina, Small'
GUITAR = 'guitar/SpanishClassicalGuitar-SFZ-20190618/samples'
DOUBLE_BASS = 'VSCO-2-CE/Strings/Solo Contrabass/Pizz'
NOTE = r'(?P<note>[A-G]#?\d)'
LONG_NOTE_MS = 180
STRUM_STEP_MS = 9
CHORDS = {'F': (65, 69, 72), 'Bb': (65, 70, 74), 'C7': (64, 67, 70)}


class Track:
    def __init__(self, instrument, gain, pan=0, room=0.2, shift=0, release=0.08, damped=False):
        self.instrument = instrument
        self.gain = gain
        self.pan = pan
        self.room = room
        self.shift = shift
        self.release = release
        self.damped = damped
        self.events = []

    def play(self, at, note, strength, length):
        number = midi(note) if isinstance(note, str) else note
        if number is not None:
            number += self.shift
        self.events.append((at, number, strength, length))

    def heard(self, at, length):
        later = [event[0] for event in self.events if event[0] > at + 40]
        return min(length, min(later) - at) if self.damped and later else length

    def render(self, frames, lead_in):
        out = np.zeros((frames, 2))
        angle = (self.pan + 1) * np.pi / 4
        sides = np.array([np.cos(angle), np.sin(angle)]) * np.sqrt(2)
        for at, number, strength, length in self.events:
            sound, attack = self.instrument.play(number, strength, self.heard(at, length) / 1000,
                                                 self.release)
            start = lead_in + round(at * RATE / 1000) - attack
            skip = max(0, -start)
            start = max(0, start)
            sound = sound[skip:skip + frames - start]
            out[start:start + len(sound)] += sound * sides * self.gain
        return out


class Band:
    def __init__(self, samples):
        root = Path(samples)
        guitar = Instrument(root / GUITAR, f'^{NOTE}', octave=0)
        self.tracks = {
            'whistle': Track(Instrument(root / OCARINA / 'Staccato', f'_{NOTE}', octave=12), 0.38,
                             0.05, 0.3, 12, 0.03),
            'whistle-long': Track(Instrument(root / OCARINA / 'Sustain', f'_{NOTE}', octave=12),
                                  0.27, 0.05, 0.3, 12, 0.14),
            'glockenspiel': Track(Instrument(root / STRUCK / 'Glockenspiel',
                                             f'(?P<layer>soft|medium)_{NOTE}',
                                             {'soft': 0.6, 'medium': 1}, 12, partials=1), 0.42,
                                  0.25, 0.3, 12, 0.35),
            'guitar': Track(guitar, 0.7, -0.2, 0.2, release=0.12),
            'strum': Track(guitar, 0.42, -0.25, 0.18, release=0.09, damped=True),
            'bass': Track(Instrument(root / DOUBLE_BASS, f'Pizz_{NOTE}_v1', octave=12), 0.62, 0,
                          0.08, release=0.08, damped=True),
            'woodblock': Track(Instrument(root / STRUCK / 'Woodblock', 'click_f_', tuned=False),
                               0.42, -0.3, 0.25),
            'cajon': Track(Instrument(root / STRUCK / 'Cajon', 'hit3_(mp|p)', tuned=False), 0.6, 0,
                           0.14),
            'claps': Track(Instrument(root / STRUCK / 'Claps', 'Clap_rr[2-5]', tuned=False), 0.8,
                           0.2, 0.3),
        }

    def tune(self, at, note, strength=0.8, length=150):
        name = 'whistle-long' if length > LONG_NOTE_MS else 'whistle'
        self.tracks[name].play(at, note, strength, length)

    def bell(self, at, note, strength=0.7, length=350):
        self.tracks['glockenspiel'].play(at, note, strength, length)

    def pluck(self, at, note, strength=0.8, length=260):
        self.tracks['guitar'].play(at, note, strength, length)

    def strum(self, at, chord, strength=0.5, length=170):
        for i, number in enumerate(CHORDS[chord]):
            self.tracks['strum'].play(at - STRUM_STEP_MS + i * STRUM_STEP_MS, number, strength,
                                      length)

    def bass(self, at, note, strength=0.8, length=170):
        self.tracks['bass'].play(at, note, strength, length)

    def block(self, at, strength=0.7):
        self.tracks['woodblock'].play(at, None, strength, 200)

    def thump(self, at, strength=0.7):
        self.tracks['cajon'].play(at, None, strength, 220)

    def clap(self, at, strength=0.7):
        self.tracks['claps'].play(at, None, strength, 280)
