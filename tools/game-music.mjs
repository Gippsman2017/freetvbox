import {execFileSync} from 'node:child_process'
import {mkdirSync, writeFileSync} from 'node:fs'
import {dirname, join} from 'node:path'

const RATE = 48000
const BOX_PEAK = 0.09
const LISTEN_PEAK = 0.7
const PASSES = 3
const EVENT_BYTES = 4
const ECHO_LIMIT = 24000
const CHECK_POINTS = 16
const TRACKS = ['lead', 'harmony', 'bass', 'drums']
const INSTRUMENTS = ['lead', 'harmony', 'bass']

const main = ([mode, target]) => {
  if (mode === '--c') return writeC(target)
  return writeListening(mode ?? 'build/game-music')
}

const writeListening = (outDirectory) => {
  mkdirSync(outDirectory, {recursive: true})
  console.table(Object.keys(songs).map((name) => writeSong({name, outDirectory})))
}

const writeC = (path) => {
  mkdirSync(dirname(path), {recursive: true})
  const built = Object.keys(songs).map(builtSong)
  writeFileSync(path, cSongs(built))
  const checksPath = path.replace(/\.c$/, '_checks.c')
  writeFileSync(checksPath, cChecks(built))
  console.log(path)
  console.log(checksPath)
}

const builtSong = (name) => {
  const song = songs[name]
  const events = songEvents(song)
  const {loop, echoSamples} = renderedLoop({song, events})
  const level = song.level ?? 1
  const gain = BOX_PEAK * level / peakOf(loop)
  const box = pcm(scaled(loop, gain))
  const seam = seamCheck(box)
  if (seam.seamJump > seam.largestJump) throw new Error(`${name}: the loop seam jumps`)
  return {name, song, events, loop, box, gain, level, echoSamples, seam}
}

const writeSong = ({name, outDirectory}) => {
  const {song, events, loop, box, level, echoSamples, seam} = builtSong(name)
  const listen = pcm(normalise(loop, LISTEN_PEAK * level))
  if (clippedCount(listen)) throw new Error(`${name}: the listening copy clips`)
  writeFileSync(join(outDirectory, `${name}.wav`), wav(box))
  const twicePath = join(outDirectory, `${name}-twice.wav`)
  const twice = new Int16Array(listen.length * 2)
  twice.set(listen)
  twice.set(listen, listen.length)
  writeFileSync(twicePath, wav(twice))
  encodeMp3({from: twicePath, to: join(outDirectory, `${name}.mp3`)})
  return {
    name,
    seconds: +(box.length / RATE).toFixed(1),
    bars: song.form.length * 8,
    events: events.length,
    noteBytes: events.length * EVENT_BYTES,
    echoKB: Math.round(echoSamples * 4 / 1024),
    seamJump: seam.seamJump,
    largestJump: seam.largestJump,
    boxPeak: seam.peak,
  }
}

const cSongs = (built) => [
  '#include "sound_music.h"',
  '',
  cDrums(),
  ...built.flatMap(cTracks),
  'const struct music_song music_songs[] = {',
  ...built.map(cSong),
  '};',
  `const int music_song_count = ${built.length};`,
  '',
].join('\n')

const cDrums = () => [
  'static const struct music_drum drums[] = {',
  ...Object.values(drumKit).map((hit) => `  {${[
    hit.gain, samples(hit.ms), hit.tone?.from ?? 0, hit.tone?.to ?? 0, hit.noise,
    hit.period ?? 1, hit.soften ?? hit.highPass ?? 1, hit.highPass ? 1 : 0,
  ].join(', ')}},`),
  '};',
  '',
].join('\n')

const cTracks = ({name, song, events}) => TRACKS.flatMap((track) => {
  const trackEvents = events.filter((event) => event.channel === track)
  if (!trackEvents.length) return []
  const rows = trackEvents.map((event) => {
    const stepSamples = samplesPerStep(song)
    const step = event.start / stepSamples
    const steps = event.length / stepSamples
    const note = track === 'drums' ? Object.keys(drumKit).indexOf(event.hit) : event.midi
    if (step > 65535 || steps > 255 || note < 0 || note > 255) {
      throw new Error(`${name} ${track}: an event does not fit the C table`)
    }
    return `{${step}, ${steps}, ${note}}`
  })
  return [
    `static const struct music_event ${name}_${track}[] = {`,
    ...chunks(rows, 6).map((row) => `  ${row.join(', ')},`),
    '};',
    '',
  ].join('\n')
})

const cSong = ({name, song, events, gain, echoSamples}) => {
  if (echoSamples > ECHO_LIMIT) throw new Error(`${name}: the echo is longer than the C buffer`)
  const instruments = INSTRUMENTS.map((track) => cInstrument(song[track]))
  const tracks = TRACKS.map((track) => events.some((event) => event.channel === track)
    ? `{${name}_${track}, sizeof ${name}_${track} / sizeof ${name}_${track}[0]}`
    : '{0, 0}')
  return [
    `  {"${name}", ${samplesPerStep(song)}, ${song.form.length * 8 * song.stepsPerBar}, ${gain},`,
    `    ${echoSamples}, ${song.echo.send}, ${song.echo.feedback},`,
    `    {${instruments.join(',\n      ')}},`,
    `    {${tracks.join(',\n      ')}},`,
    '    drums, sizeof drums / sizeof drums[0]},',
  ].join('\n')
}

const cInstrument = (instrument) => {
  if (!instrument) return '{MUSIC_TRIANGLE, 0, 0, 0, 0, 0, 0, 1, 0}'
  const {wave, duty = 0.5, gain, gate, decayMs, sustain, releaseMs, soften = 1, vibrato = 0} =
    instrument
  const kind = wave === 'pulse' ? 'MUSIC_PULSE' : 'MUSIC_TRIANGLE'
  return `{${kind}, ${duty}, ${gain}, ${gate}, ${samples(decayMs)}, ${sustain}, ` +
    `${samples(releaseMs)}, ${soften}, ${vibrato}}`
}

const cChecks = (built) => [
  '#include <stdint.h>',
  '',
  'struct music_check {',
  '  const char *song;',
  '  uint32_t frame;',
  '  int16_t value;',
  '  int16_t peak;',
  '  uint64_t energy;',
  '};',
  '',
  'const struct music_check music_checks[] = {',
  ...built.flatMap(({name, box, seam}) => range(CHECK_POINTS).map((index) => {
    const frame = Math.floor(index * box.length / CHECK_POINTS) + 123
    return `  {"${name}", ${frame}, ${box[frame]}, ${seam.peak}, ${energyOf(box)}},`
  })),
  '};',
  `const int music_check_count = ${built.length * CHECK_POINTS};`,
  '',
].join('\n')

const chunks = (items, size) => range(Math.ceil(items.length / size))
  .map((index) => items.slice(index * size, (index + 1) * size))

const songs = {
  snake: {
    bpm: 120,
    level: 0.85,
    stepsPerBar: 16,
    scale: 'E F G# A B C D',
    drone: 'E',
    lead: {wave: 'pulse', duty: 0.25, gain: 0.4, gate: 0.92, decayMs: 260, sustain: 0.55,
      releaseMs: 50, soften: 0.26, vibrato: 0.006},
    harmony: {wave: 'triangle', gain: 0.16, gate: 0.8, decayMs: 200, sustain: 0.35,
      releaseMs: 40},
    bass: {wave: 'triangle', gain: 0.34, gate: 0.95, decayMs: 600, sustain: 0.7, releaseMs: 60},
    echo: {steps: 3, feedback: 0.3, send: 0.28},
    bassPattern: 'R:8 R:4 5:4',
    arp: {tones: [0, 1, 2, 1], steps: 4},
    drumPatterns: {maqsum: 'd.t...t.d...t...', fill: 'd.t.a.t.d.a.t.a.'},
    sections: {
      A: {
        chords: 'E | E | F | E | E | Am | F | E',
        melody: `E5:4 F5:2 G#5:2 A5:4 G#5:2 F5:2 | E5:8 r:2 B4:2 E5:2 F5:2 |
          G#5:4 A5:2 B5:2 C6:4 B5:2 A5:2 | B5:8 A5:2 G#5:2 F5:4 |
          E5:4 F5:2 G#5:2 A5:4 B5:4 | C6:4 B5:2 A5:2 B5:4 C6:2 D6:2 |
          C6:2 B5:2 A5:2 G#5:2 A5:4 F5:4 | E5:12 r:4`,
      },
      B: {
        chords: 'Am | Am | E | E | Dm | F | E | E',
        melody: `A5:4 C6:4 E6:6 D6:2 | C6:2 D6:2 C6:2 B5:2 A5:8 | G#5:4 B5:4 E6:6 F6:2 |
          E6:2 F6:2 E6:2 D6:2 C6:4 B5:4 | D6:4 F6:4 A6:4 F6:4 | E6:2 F6:2 E6:2 D6:2 C6:4 A5:4 |
          B5:4 C6:2 B5:2 A5:2 G#5:2 F5:4 | E5:8 r:8`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'maqsum'},
      {section: 'B', arp: false, drums: 'maqsum'},
      {section: 'A', arp: true, drums: 'maqsum'},
      {section: 'B', arp: true, drums: 'fill'},
    ],
  },
  tennis: {
    bpm: 125,
    stepsPerBar: 16,
    scale: 'C D E F G A B',
    lead: {wave: 'pulse', duty: 0.5, gain: 0.5, gate: 0.55, decayMs: 90, sustain: 0.35,
      releaseMs: 25, soften: 0.3, vibrato: 0},
    harmony: {wave: 'pulse', duty: 0.25, gain: 0.15, gate: 0.5, decayMs: 60, sustain: 0.2,
      releaseMs: 20, soften: 0.25},
    bass: {wave: 'triangle', gain: 0.36, gate: 0.6, decayMs: 120, sustain: 0.5, releaseMs: 25},
    echo: {steps: 2, feedback: 0.25, send: 0.2},
    bassPattern: 'R:2 8:2 R:2 8:2 5:2 8:2 5:2 8:2',
    arp: {tones: [0, 1, 2, 1], steps: 2},
    drumPatterns: {light: 'k...h...k...h...', full: 'k.h.s.h.k.k.s.h.'},
    sections: {
      A: {
        chords: 'C | Am | F | G | C | Am | Dm G | C',
        melody: `C5:2 E5:2 G5:2 C6:2 r:2 G5:2 C6:4 | A5:2 C6:2 E6:2 C6:2 r:2 A5:2 E5:4 |
          F5:2 A5:2 C6:2 F6:2 r:2 E6:2 D6:4 | B5:2 D6:2 G6:4 F6:2 E6:2 D6:4 |
          C6:2 r:2 C6:2 E6:2 G6:4 E6:4 | A6:2 G6:2 E6:2 C6:2 D6:4 E6:4 |
          F6:4 D6:4 B5:4 G5:4 | C6:4 G5:2 E5:2 C5:4 r:4`,
      },
      B: {
        chords: 'F | G | Em | Am | F | G | C | G7',
        melody: `A5:4 r:2 A5:2 C6:4 A5:4 | B5:4 r:2 B5:2 D6:4 B5:4 |
          G5:2 B5:2 E6:4 D6:2 B5:2 G5:4 | A5:2 C6:2 E6:4 r:4 E6:2 D6:2 |
          C6:4 A5:2 F5:2 C6:4 F6:4 | D6:4 B5:2 G5:2 D6:4 G6:4 |
          E6:2 D6:2 C6:2 D6:2 E6:4 G6:4 | F6:2 E6:2 D6:2 B5:2 G5:4 r:4`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'light'},
      {section: 'B', arp: true, drums: 'full'},
      {section: 'A', arp: true, drums: 'full'},
      {section: 'B', arp: true, drums: 'full'},
    ],
  },
  bricks: {
    bpm: 144,
    stepsPerBar: 16,
    scale: 'E F# G A B C D',
    lead: {wave: 'pulse', duty: 0.25, gain: 0.38, gate: 0.8, decayMs: 150, sustain: 0.5,
      releaseMs: 30, soften: 0.35, vibrato: 0.003},
    harmony: {wave: 'pulse', duty: 0.125, gain: 0.14, gate: 0.7, decayMs: 50, sustain: 0.25,
      releaseMs: 12, soften: 0.3},
    bass: {wave: 'triangle', gain: 0.4, gate: 0.75, decayMs: 100, sustain: 0.6, releaseMs: 20},
    echo: {steps: 3, feedback: 0.3, send: 0.22},
    bassPattern: 'R:2 R:2 R:2 R:2 R:2 R:2 5:2 8:2',
    arp: {tones: [0, 1, 2, 1], steps: 1},
    drumPatterns: {drive: 'k.h.s.h.k.h.s.hh', fill: 'k.h.s.hkk.h.s.ss'},
    sections: {
      A: {
        chords: 'Em | C | G | D | Em | C | Am | B',
        melody: `E5:2 E5:2 G5:2 E5:2 B5:2 E5:2 A5:2 G5:2 | E5:2 E5:2 G5:2 E5:2 C6:4 B5:4 |
          D5:2 D5:2 G5:2 D5:2 B5:2 D5:2 A5:2 G5:2 | F#5:4 A5:4 D6:4 C6:2 A5:2 |
          E5:2 E5:2 G5:2 E5:2 B5:2 E5:2 A5:2 G5:2 | E5:2 G5:2 C6:2 E6:2 D6:4 C6:4 |
          C6:4 B5:2 A5:2 E5:4 A5:4 | B5:4 D#6:4 F#6:4 B5:4`,
      },
      B: {
        chords: 'C | D | Em | Em | C | D | B | B',
        melody: `G5:4 E5:4 C6:6 B5:2 | A5:4 F#5:4 D6:6 C6:2 | B5:4 G5:4 E6:8 |
          D6:2 E6:2 D6:2 B5:2 G5:4 B5:4 | C6:4 E6:4 G6:6 E6:2 | F#6:4 D6:4 A6:6 F#6:2 |
          F#6:2 D#6:2 B5:2 F#5:2 D#6:2 B5:2 F#5:2 D#5:2 | B5:8 r:8`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'drive'},
      {section: 'B', arp: true, drums: 'drive'},
      {section: 'A', arp: true, drums: 'drive'},
      {section: 'B', arp: true, drums: 'fill'},
    ],
  },
  runner: {
    bpm: 150,
    stepsPerBar: 16,
    scale: 'G A B C D E F#',
    lead: {wave: 'pulse', duty: 0.25, gain: 0.38, gate: 0.75, decayMs: 120, sustain: 0.5,
      releaseMs: 25, soften: 0.35, vibrato: 0.003},
    harmony: {wave: 'pulse', duty: 0.5, gain: 0.12, gate: 0.5, decayMs: 40, sustain: 0.2,
      releaseMs: 12, soften: 0.25},
    bass: {wave: 'triangle', gain: 0.4, gate: 0.7, decayMs: 90, sustain: 0.55, releaseMs: 18},
    echo: {steps: 3, feedback: 0.28, send: 0.2},
    bassPattern: 'R:2 R:1 R:1 5:2 R:2 8:2 R:1 R:1 5:2 R:2',
    arp: {tones: [0, 1, 2, 3], steps: 1},
    drumPatterns: {run: 'k.h.s.h.k.hks.h.', light: 'k...h...k...h...'},
    sections: {
      A: {
        chords: 'G | D | Em | C | G | D | C | D',
        melody: `G5:2 B5:2 D6:2 B5:2 G5:2 B5:2 D6:4 | F#5:2 A5:2 D6:2 A5:2 F#6:4 E6:4 |
          E6:2 D6:2 B5:2 G5:2 E5:4 G5:4 | C6:4 E6:4 G6:4 E6:4 |
          G6:2 F#6:2 D6:2 B5:2 G5:2 B5:2 D6:4 | A5:2 D6:2 F#6:2 A6:2 G6:4 F#6:4 |
          E6:4 C6:4 G5:2 C6:2 E6:4 | D6:8 A5:4 F#5:4`,
      },
      B: {
        chords: 'Em | C | G | D | Em | C | Am | D',
        melody: `B5:6 G5:2 E5:4 G5:4 | C6:6 G5:2 E5:4 G5:4 | D6:6 B5:2 G5:4 B5:4 |
          A5:4 D6:4 F#6:4 D6:4 | G6:4 E6:4 B5:4 E6:4 | E6:4 C6:4 G5:4 C6:4 |
          A5:2 C6:2 E6:2 A6:2 G6:4 E6:4 | F#6:4 E6:4 D6:4 A5:4`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'run'},
      {section: 'B', arp: false, drums: 'light'},
      {section: 'A', arp: true, drums: 'run'},
      {section: 'B', arp: true, drums: 'run'},
    ],
  },
  golf: {
    bpm: 100,
    level: 0.7,
    stepsPerBar: 16,
    scale: 'C D E F G A B',
    lead: {wave: 'pulse', duty: 0.5, gain: 0.4, gate: 0.85, decayMs: 350, sustain: 0.5,
      releaseMs: 70, soften: 0.12, vibrato: 0.003},
    bass: {wave: 'triangle', gain: 0.34, gate: 0.85, decayMs: 400, sustain: 0.55, releaseMs: 50},
    echo: {steps: 3, feedback: 0.22, send: 0.2},
    bassPattern: 'R:8 5:8',
    drumPatterns: {none: '................', soft: '....h.......h...'},
    sections: {
      A: {
        chords: 'C | F | C | G | C | F | G | C',
        melody: `E5:4 G5:4 C6:8 | A5:4 C6:4 A5:4 F5:4 | G5:4 E5:4 C5:4 E5:4 | D5:8 G5:8 |
          E5:4 G5:4 C6:4 E6:4 | F6:4 E6:4 D6:4 C6:4 | D6:4 B5:4 G5:4 B5:4 | C6:12 r:4`,
      },
      B: {
        chords: 'F | G | Em | Am | F | C | G | G',
        melody: `A5:4 F5:4 A5:4 C6:4 | B5:4 G5:4 B5:4 D6:4 | E6:6 D6:2 B5:4 G5:4 | A5:8 C6:8 |
          C6:4 A5:4 F5:4 A5:4 | G5:4 E5:4 G5:4 C6:4 | D6:6 C6:2 B5:4 A5:4 | G5:12 r:4`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'none'},
      {section: 'B', arp: false, drums: 'soft'},
      {section: 'A', arp: false, drums: 'soft'},
      {section: 'B', arp: false, drums: 'soft'},
    ],
  },
  racer: {
    bpm: 160,
    stepsPerBar: 16,
    scale: 'A B C D E F G',
    lead: {wave: 'pulse', duty: 0.25, gain: 0.36, gate: 0.85, decayMs: 100, sustain: 0.55,
      releaseMs: 20, soften: 0.4, vibrato: 0.004},
    harmony: {wave: 'pulse', duty: 0.125, gain: 0.12, gate: 0.6, decayMs: 40, sustain: 0.25,
      releaseMs: 10, soften: 0.3},
    bass: {wave: 'triangle', gain: 0.4, gate: 0.8, decayMs: 70, sustain: 0.6, releaseMs: 12},
    echo: {steps: 3, feedback: 0.25, send: 0.18},
    bassPattern: 'R:1 R:1 8:1 R:1 R:1 R:1 8:1 R:1 R:1 R:1 8:1 R:1 5:1 5:1 8:1 5:1',
    arp: {tones: [0, 2, 1, 2], steps: 1},
    drumPatterns: {race: 'k.h.s.hkk.h.s.hh', roll: 'k.h.s.hkk.hss.ss'},
    sections: {
      A: {
        chords: 'Am | Am | F | G | Am | Am | F | E',
        melody: `A5:2 A5:1 A5:1 C6:2 A5:2 E6:2 A5:2 D6:2 C6:2 | B5:2 C6:2 B5:2 A5:2 E5:4 A5:4 |
          F5:2 A5:2 C6:2 F6:2 E6:2 C6:2 A5:4 | G5:2 B5:2 D6:2 G6:2 F6:2 D6:2 B5:4 |
          A5:2 A5:1 A5:1 C6:2 A5:2 E6:2 A5:2 G6:2 E6:2 | A6:4 G6:2 E6:2 C6:4 E6:4 |
          F6:2 E6:2 C6:2 A5:2 F6:2 E6:2 C6:2 A5:2 | G#5:4 B5:4 E6:4 G#6:4`,
      },
      B: {
        chords: 'F | G | Am | Am | F | G | E | E',
        melody: `C6:4 A5:4 F5:4 A5:4 | D6:4 B5:4 G5:4 B5:4 | E6:4 C6:4 A5:4 C6:4 |
          E6:2 F6:2 E6:2 D6:2 C6:4 B5:4 | A6:4 F6:4 C6:4 F6:4 | B6:4 G6:4 D6:4 G6:4 |
          G#6:2 E6:2 B5:2 G#5:2 E6:2 B5:2 G#5:2 E5:2 | E6:12 r:4`,
      },
    },
    form: [
      {section: 'A', arp: false, drums: 'race'},
      {section: 'B', arp: true, drums: 'race'},
      {section: 'A', arp: true, drums: 'race'},
      {section: 'B', arp: true, drums: 'roll'},
    ],
  },
}

const drumKit = {
  k: {gain: 0.42, ms: 110, tone: {from: 150, to: 45}, noise: 0},
  s: {gain: 0.32, ms: 120, tone: {from: 190, to: 150}, noise: 0.8, period: 2, soften: 0.5},
  b: {gain: 0.16, ms: 140, tone: null, noise: 1, period: 1, soften: 0.2},
  h: {gain: 0.1, ms: 30, tone: null, noise: 1, period: 1, highPass: 0.35},
  d: {gain: 0.4, ms: 170, tone: {from: 125, to: 85}, noise: 0},
  t: {gain: 0.16, ms: 45, tone: {from: 720, to: 620}, noise: 0.6, period: 1, highPass: 0.5},
  a: {gain: 0.08, ms: 35, tone: {from: 720, to: 620}, noise: 0.6, period: 1, highPass: 0.5},
}

const songEvents = (song) => {
  const stepSamples = samplesPerStep(song)
  if (!Number.isInteger(stepSamples)) throw new Error(`${song.bpm} BPM has no whole step`)
  const barSteps = song.stepsPerBar
  return song.form.flatMap((part, index) => {
    const section = song.sections[part.section]
    const chords = parsedChords(section.chords)
    const firstStep = index * chords.length * barSteps
    const context = {song, part, chords, firstStep, stepSamples}
    return [
      ...melodyEvents({...context, melody: parsedMelody({song, section})}),
      ...(part.arp ? arpEvents(context) : []),
      ...bassEvents(context),
      ...drumEvents(context),
    ]
  })
}

const melodyEvents = ({song, chords, firstStep, stepSamples, melody}) => melody
  .filter((note) => note.midi !== null)
  .map((note) => {
    checkInKey({song, chord: chordAt({song, chords, step: note.step}), midi: note.midi})
    return noteEvent({channel: 'lead', step: firstStep + note.step, steps: note.steps,
      midi: note.midi, stepSamples})
  })

const arpEvents = ({song, chords, firstStep, stepSamples}) => {
  const {tones, steps} = song.arp
  const total = chords.length * song.stepsPerBar
  return range(total / steps).map((index) => {
    const chord = chordAt({song, chords, step: index * steps})
    const tone = chord.intervals[tones[index % tones.length] % chord.intervals.length]
    return noteEvent({channel: 'harmony', step: firstStep + index * steps, steps,
      midi: arpRoot(chord.root) + tone, stepSamples})
  })
}

const bassEvents = ({song, chords, firstStep, stepSamples}) => {
  const pattern = parsedPattern(song.bassPattern, song.stepsPerBar)
  return chords.flatMap((_, bar) => pattern.map(({degree, step, steps}) => {
    const chord = song.drone
      ? chordOf(song.drone)
      : chordAt({song, chords, step: bar * song.stepsPerBar + step})
    return noteEvent({channel: 'bass', step: firstStep + bar * song.stepsPerBar + step, steps,
      midi: bassRoot(chord.root) + degreeInterval(chord, degree), stepSamples})
  }))
}

const drumEvents = ({song, part, chords, firstStep, stepSamples}) => {
  const pattern = song.drumPatterns[part.drums]
  const wrongLength = pattern.length !== song.stepsPerBar
  if (wrongLength) throw new Error(`Drum bar ${pattern} is the wrong length`)
  const hits = [...pattern].flatMap((hit, step) => hit === '.' ? [] : [{hit, step}])
  return chords.flatMap((_, bar) => hits.map(({hit, step}, index) => {
    const next = hits[index + 1]?.step ?? song.stepsPerBar
    return {channel: 'drums', hit, start: (firstStep + bar * song.stepsPerBar + step) * stepSamples,
      length: (next - step) * stepSamples}
  }))
}

const noteEvent = ({channel, step, steps, midi, stepSamples}) =>
  ({channel, midi, start: step * stepSamples, length: steps * stepSamples})

const parsedMelody = ({song, section}) => {
  const bars = section.melody.split('|')
  let step = 0
  return bars.flatMap((bar, index) => {
    const notes = bar.trim().split(/\s+/).map(parsedNote)
    const length = notes.reduce((total, note) => total + note.steps, 0)
    if (length !== song.stepsPerBar) throw new Error(`Melody bar ${index + 1} has ${length} steps`)
    return notes.map((note) => {
      const placed = {...note, step}
      step += note.steps
      return placed
    })
  })
}

const parsedNote = (token) => {
  const [name, steps] = token.split(':')
  return {midi: name === 'r' ? null : midiOf(name), steps: Number(steps)}
}

const parsedPattern = (pattern, stepsPerBar) => {
  let step = 0
  const notes = pattern.split(/\s+/).map((token) => {
    const [degree, steps] = token.split(':')
    const placed = {degree, step, steps: Number(steps)}
    step += placed.steps
    return placed
  })
  if (step !== stepsPerBar) throw new Error(`Bass pattern ${pattern} has ${step} steps`)
  return notes
}

const parsedChords = (chart) => chart.split('|').map((bar) => bar.trim().split(/\s+/).map(chordOf))

const chordAt = ({song, chords, step}) => {
  const bar = chords[Math.floor(step / song.stepsPerBar)]
  return bar[Math.floor((step % song.stepsPerBar) / (song.stepsPerBar / bar.length))]
}

const chordOf = (name) => {
  const [, letter, accidental, quality] = name.match(/^([A-G])([#b]?)(.*)$/)
  const intervals = chordQualities[quality]
  if (!intervals) throw new Error(`Unknown chord ${name}`)
  return {root: pitchClass(letter, accidental), intervals}
}

const chordQualities = {
  '': [0, 4, 7],
  m: [0, 3, 7],
  7: [0, 4, 7, 10],
  maj7: [0, 4, 7, 11],
  m7: [0, 3, 7, 10],
}

const degreeInterval = (chord, degree) => {
  if (degree === 'R') return 0
  if (degree === '8') return 12
  if (degree === '3') return chord.intervals[1]
  if (degree === '5') return chord.intervals[2]
  if (degree === '7') return chord.intervals[3] ?? 12
  throw new Error(`Unknown bass degree ${degree}`)
}

const checkInKey = ({song, chord, midi}) => {
  const scale = song.scale.split(' ').map((name) => pitchClass(name[0], name.slice(1)))
  const chordTones = chord.intervals.map((interval) => (chord.root + interval) % 12)
  const pitch = midi % 12
  if (!scale.includes(pitch) && !chordTones.includes(pitch)) {
    throw new Error(`MIDI note ${midi} is outside the key and the chord`)
  }
}

const midiOf = (name) => {
  const [, letter, accidental, octave] = name.match(/^([A-G])([#b]?)(\d)$/)
  return 12 * (Number(octave) + 1) + pitchClass(letter, accidental)
}

const pitchClass = (letter, accidental) => {
  const natural = {C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11}[letter]
  const shift = accidental === '#' ? 1 : accidental === 'b' ? -1 : 0
  return (natural + shift + 12) % 12
}

const bassRoot = (pitch) => 40 + (pitch - 4 + 12) % 12

const arpRoot = (pitch) => 57 + (pitch - 9 + 12) % 12

const renderedLoop = ({song, events}) => {
  const loopLength = song.form.length * 8 * song.stepsPerBar * samplesPerStep(song)
  const dry = new Float64Array(loopLength)
  const send = new Float64Array(loopLength)
  for (const event of events) renderEvent({song, event, dry, send})
  const echoSamples = song.echo.steps * samplesPerStep(song)
  const passes = withEcho({dry, send, echo: song.echo, echoSamples})
  const second = passes.subarray(loopLength, 2 * loopLength)
  const third = passes.subarray(2 * loopLength, 3 * loopLength)
  const gainToBox = BOX_PEAK / peakOf(second)
  const same = pcm(scaled(second, gainToBox)).every((value, i) =>
    value === Math.round(third[i] * gainToBox * 32767))
  if (!same) throw new Error('The second and third passes differ')
  return {loop: Float64Array.from(second), echoSamples}
}

const withEcho = ({dry, send, echo, echoSamples}) => {
  const length = dry.length
  const out = new Float64Array(length * PASSES)
  const line = new Float64Array(echoSamples)
  for (let i = 0; i < out.length; i++) {
    const slot = i % echoSamples
    const delayed = line[slot]
    line[slot] = send[i % length] * echo.send + delayed * echo.feedback
    out[i] = dry[i % length] + delayed
  }
  return out
}

const renderEvent = ({song, event, dry, send}) => {
  const voice = event.channel === 'drums'
    ? drumHit({hit: drumKit[event.hit], length: event.length})
    : instrumentNote({instrument: song[event.channel], midi: event.midi, length: event.length})
  const sends = event.channel === 'lead' || event.channel === 'harmony'
  for (let i = 0; i < voice.length; i++) {
    const at = (event.start + i) % dry.length
    dry[at] += voice[i]
    if (sends) send[at] += voice[i]
  }
}

const instrumentNote = ({instrument, midi, length}) => {
  const {wave, duty = 0.5, gain, gate, decayMs, sustain, releaseMs, soften = 1, vibrato = 0} =
    instrument
  const sounding = Math.floor(length * gate)
  const out = new Float64Array(sounding)
  const pitch = 440 * 2 ** ((midi - 69) / 12)
  const vibratoStart = samples(120)
  let phase = 0
  let lfoPhase = 0
  let smoothed = 0
  for (let i = 0; i < sounding; i++) {
    const wobble = i < vibratoStart ? 0 : vibrato * triangle(lfoPhase)
    lfoPhase = (lfoPhase + 5.5 / RATE) % 1
    phase = (phase + pitch * (1 + wobble) / RATE) % 1
    const raw = wave === 'pulse' ? (phase < duty ? 1 : -1) : triangle(phase)
    smoothed += soften * (raw - smoothed)
    out[i] = smoothed * gain * envelope({index: i, count: sounding, decayMs, sustain, releaseMs})
  }
  return out
}

const drumHit = ({hit, length}) => {
  const count = Math.min(samples(hit.ms), length)
  const out = new Float64Array(count)
  let phase = 0
  let register = 1
  let smoothed = 0
  for (let i = 0; i < count; i++) {
    if (hit.noise && i % (hit.period ?? 1) === 0) register = stepRegister(register)
    const noise = (register & 1) ? 1 : -1
    smoothed += (hit.soften ?? hit.highPass ?? 1) * (noise - smoothed)
    const shapedNoise = hit.highPass ? noise - smoothed : smoothed
    const left = 1 - i / count
    const sweep = hit.tone ? hit.tone.from * (hit.tone.to / hit.tone.from) ** (i / count) : 0
    phase = (phase + sweep / RATE) % 1
    const tone = hit.tone ? triangle(phase) : 0
    const attack = Math.min(1, i / samples(1))
    out[i] = hit.gain * attack * left * left * (tone + hit.noise * shapedNoise)
  }
  return out
}

const stepRegister = (register) => {
  const bit = (register ^ (register >> 1)) & 1
  return (register >> 1) | (bit << 14)
}

const envelope = ({index, count, decayMs, sustain, releaseMs}) => {
  const attack = samples(2)
  const release = Math.min(samples(releaseMs), count - attack)
  const releaseStart = count - release
  const level = index < attack
    ? index / attack
    : Math.max(sustain, 1 - (1 - sustain) * (index - attack) / samples(decayMs))
  if (index < releaseStart) return level
  return level * (count - index) / release
}

const triangle = (phase) => 1 - 4 * Math.abs(phase - 0.5)

const seamCheck = (loop) => {
  let largestJump = 0
  let peak = 0
  for (let i = 1; i < loop.length; i++) {
    largestJump = Math.max(largestJump, Math.abs(loop[i] - loop[i - 1]))
    peak = Math.max(peak, Math.abs(loop[i]))
  }
  return {seamJump: Math.abs(loop[0] - loop[loop.length - 1]), largestJump, peak}
}

const energyOf = (loop) => loop.reduce((total, value) => total + Math.abs(value), 0)

const clippedCount = (loop) => loop.filter((value) => Math.abs(value) >= 32767).length

const encodeMp3 = ({from, to}) => execFileSync('ffmpeg',
  ['-y', '-loglevel', 'error', '-i', from, '-codec:a', 'libmp3lame', '-b:a', '160k', to])

const samplesPerStep = (song) => RATE * 60 / (song.bpm * song.stepsPerBar / 4)

const range = (count) => Array.from({length: count}, (_, index) => index)

const peakOf = (part) => part.reduce((most, value) => Math.max(most, Math.abs(value)), 0)

const scaled = (part, amount) => part.map((value) => value * amount)

const normalise = (part, peak) => scaled(part, peak / peakOf(part))

const pcm = (part) => {
  const out = new Int16Array(part.length)
  for (let i = 0; i < part.length; i++) out[i] = Math.round(part[i] * 32767)
  return out
}

const wav = (samplesIn) => {
  const data = Buffer.from(samplesIn.buffer, samplesIn.byteOffset, samplesIn.byteLength)
  const header = Buffer.alloc(44)
  header.write('RIFF', 0)
  header.writeUInt32LE(36 + data.length, 4)
  header.write('WAVEfmt ', 8)
  header.writeUInt32LE(16, 16)
  header.writeUInt16LE(1, 20)
  header.writeUInt16LE(1, 22)
  header.writeUInt32LE(RATE, 24)
  header.writeUInt32LE(RATE * 2, 28)
  header.writeUInt16LE(2, 32)
  header.writeUInt16LE(16, 34)
  header.write('data', 36)
  header.writeUInt32LE(data.length, 40)
  return Buffer.concat([header, data])
}

const samples = (ms) => Math.round(RATE * ms / 1000)

main(process.argv.slice(2))
