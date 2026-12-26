import {mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {dirname, join} from 'node:path'

const RATE = 48000
const PEAK = 0.25
const MENU_PEAK = 0.1
const TICK_PEAK = 0.06
const SOFT_PEAK = 0.18
const ENGINE_LOOP_MS = 250
const ENGINE_FIRINGS = 24
const ENGINE_RUMBLE_CYCLES = 12
const SQUEAL_LOOP_MS = 400
const SQUEAL_PITCH = 1400
const SQUEAL_WARBLE_CYCLES = 3
const SQUEAL_FLUTTER_CYCLES = 6
const FALL_YELL = new URL('sounds/fall-yell.wav', import.meta.url)
const FALL_CRASH = new URL('sounds/fall-crash.wav', import.meta.url)
const FALL_CRASH_MS = 1050
const FALL_CRASH_PEAK = 1

const main = ([mode, target]) => {
  checkEngineLoops()
  if (mode === '--c') return writeC(target)
  return writeWavs(mode ?? 'build/game-sounds')
}

const writeWavs = (outDirectory) => {
  mkdirSync(outDirectory, {recursive: true})
  for (const name of Object.keys(sounds)) {
    const path = join(outDirectory, `${name}.wav`)
    writeFileSync(path, wav(rendered(name)))
    console.log(path)
  }
}

const writeC = (path) => {
  mkdirSync(dirname(path), {recursive: true})
  const names = Object.keys(sounds)
  const arrays = names.map((name) => cArray(name, pcm(rendered(name))))
  const table = names.map((name) =>
    `  {"${name}", ${cName(name)}, sizeof ${cName(name)} / sizeof ${cName(name)}[0], ${RATE}, 0},`)
  writeFileSync(path, [
    '#include "sound_clips.h"',
    '',
    ...arrays,
    'const struct sound_clip sound_clips[] = {',
    ...table,
    '};',
    `const int sound_clip_count = ${names.length};`,
    '',
  ].join('\n'))
  console.log(path)
}

const checkEngineLoops = () => {
  if (sounds['engine-on']().length === sounds['engine-off']().length) return
  throw new Error('engine-on and engine-off: the loops differ in length')
}

const rendered = (name) => {
  const part = normalise(sounds[name](), peakFor(name))
  if (loopSounds.has(name) && seamJump(part) > largestJump(part)) {
    throw new Error(`${name}: the loop seam jumps`)
  }
  return part
}

const peakFor = (name) => {
  if (tickSounds.has(name)) return TICK_PEAK
  if (softSounds.has(name)) return SOFT_PEAK
  return menuSounds.has(name) ? MENU_PEAK : PEAK
}

const menuSounds = new Set(['focus', 'select', 'back', 'swap', 'error'])

const softSounds = new Set(['respawn'])

const tickSounds = new Set(['turn', 'cross', 'fence-tick'])

const loopSounds = new Set(['engine-on', 'engine-off', 'squeal'])

const seamJump = (part) => Math.abs(part[0] - part[part.length - 1])

const largestJump = (part) =>
  part.reduce((most, value, i) => i ? Math.max(most, Math.abs(value - part[i - 1])) : most, 0)

const sounds = {
  focus: () => tone({wave: 'triangle', from: 1046, ms: 24, release: 20}),
  select: () => sequence([
    tone({wave: 'triangle', from: 784, ms: 28, release: 12}),
    tone({wave: 'triangle', from: 1175, ms: 48, release: 40}),
  ]),
  back: () => sequence([
    tone({wave: 'triangle', from: 1175, ms: 28, release: 12}),
    tone({wave: 'triangle', from: 784, ms: 48, release: 40}),
  ]),
  swap: () => mix(
    tone({wave: 'triangle', from: 784, to: 1175, ms: 70, release: 50}),
    gain(tone({wave: 'triangle', from: 1175, to: 784, ms: 70, release: 50}), 0.8),
  ),
  error: () => mix(
    tone({wave: 'triangle', from: 220, to: 196, ms: 150, release: 100}),
    gain(tone({wave: 'square', from: 110, to: 98, ms: 140, release: 100, soften: 0.05}), 0.3),
  ),
  hit: () => mix(
    tone({wave: 'triangle', from: 440, to: 330, ms: 70, release: 55}),
    gain(tone({wave: 'square', from: 220, to: 165, ms: 50, release: 40, soften: 0.08}), 0.25),
  ),
  smash: () => mix(
    tone({wave: 'triangle', from: 660, to: 220, ms: 110, release: 80}),
    gain(tone({wave: 'square', from: 330, to: 110, ms: 90, release: 70, soften: 0.1}), 0.3),
    gain(noise({ms: 60, release: 50, soften: 0.3}), 0.35),
  ),
  denied: () => sequence([
    tone({wave: 'triangle', from: 392, ms: 70, release: 25}),
    tone({wave: 'triangle', from: 294, ms: 110, release: 80}),
  ]),
  wall: () => tone({wave: 'triangle', from: 300, ms: 45, release: 35}),
  bump: () => mix(
    spring({from: 170, to: 420, ms: 380, release: 220, wobbleHz: 14, depth: 0.1}),
    gain(thud({from: 130, to: 80, ms: 60}), 0.5),
  ),
  brick: () => mix(
    sequence([
      tone({wave: 'triangle', from: 660, ms: 35, release: 20}),
      tone({wave: 'triangle', from: 990, ms: 55, release: 45}),
    ]),
    gain(noise({ms: 30, release: 25, soften: 0.15}), 0.3),
  ),
  turn: () => mix(
    tone({wave: 'triangle', from: 560, to: 420, ms: 30, release: 24, soften: 0.6}),
    gain(noise({ms: 22, release: 18, soften: 0.12}), 0.3),
  ),
  'fence-tick': () => tone({wave: 'triangle', from: 1047, ms: 40, release: 30}),
  'fence-on': () => sequence([784, 1047, 784, 1047, 784, 1047].map((from, index) =>
    tone({wave: 'triangle', from, ms: 50, release: index === 5 ? 40 : 10}))),
  'fence-off': () => sequence([
    tone({wave: 'triangle', from: 784, ms: 75, release: 20}),
    tone({wave: 'triangle', from: 523, ms: 75, release: 60}),
  ]),
  zap: () => saturated(mix(
    gain(buzz({hz: 98, ms: 600, release: 140, flickerMs: 60}), 0.6),
    gain(crackle({ms: 640, perMs: 0.4, release: 160, seed: 0x5a9}), 0.5),
    after(70, gain(grunt.oof(), 0.9)),
    after(700, gain(noise({ms: 70, release: 60, soften: 0.3}), 0.35)),
  ), 3),
  cross: () => tone({wave: 'triangle', from: 659, to: 1047, ms: 40, release: 30, soften: 0.6}),
  'fire-on': () => mix(
    gain(noise({ms: 320, release: 220, soften: 0.4}), 0.6),
    gain(tone({wave: 'triangle', from: 220, to: 440, ms: 260, release: 120}), 0.5),
  ),
  'fire-off': () => gain(noise({ms: 260, release: 200, soften: 0.15}), 0.5),
  burn: () => saturated(mix(
    gain(whoosh({ms: 420, release: 260, from: 300, top: 2200, to: 900}), 1.2),
    gain(crackle({ms: 900, perMs: 0.18, release: 500, seed: 0xb52}), 0.7),
    gain(noise({ms: 800, release: 600, soften: 0.9}), 0.08),
    after(30, gain(grunt.ooh(), 0.9)),
  ), 1.8),
  'stone-on': () => mix(
    gain(tone({wave: 'square', from: 55, to: 82, ms: 360, release: 160, soften: 0.2}), 0.6),
    gain(noise({ms: 300, release: 160, soften: 0.08}), 0.4),
  ),
  'stone-off': () => mix(
    gain(tone({wave: 'square', from: 82, to: 49, ms: 300, release: 160, soften: 0.2}), 0.6),
    gain(noise({ms: 240, release: 160, soften: 0.08}), 0.3),
  ),
  crunch: () => saturated(mix(
    thud({from: 85, to: 38, ms: 280}),
    gain(noise({ms: 45, release: 40, soften: 0.5}), 0.5),
    gain(grunt.oomph(), 0.9),
    after(60, gain(noise({ms: 360, release: 200, soften: 0.04}), 0.25)),
    after(560, gain(crackle({ms: 360, perMs: 0.25, release: 220, seed: 0xc7c, soften: 0.25}),
      0.8)),
  ), 3),
  'snake-die': () => mix(
    pops({count: 6, everyMs: 45}),
    after(260, sequence([
      tone({wave: 'triangle', from: 311, ms: 150, release: 30}),
      tone({wave: 'triangle', from: 294, to: 196, ms: 440, release: 240, wobble: 6}),
    ])),
  ),
  respawn: () => mix(
    tone({wave: 'sine', from: 260, to: 780, ms: 170, release: 110}),
    after(140, gain(tone({wave: 'triangle', from: 1568, ms: 80, release: 70}), 0.5)),
  ),
  'bumper-get': () => sequence([
    spring({from: 300, to: 900, ms: 130, release: 40, wobbleHz: 22, depth: 0.06}),
    tone({wave: 'triangle', from: 1319, ms: 50, release: 20}),
    tone({wave: 'triangle', from: 1760, ms: 120, release: 100}),
  ]),
  'snake-life': () => mix(
    sequence([784, 988, 1175, 1568].map((from, index) =>
      tone({wave: 'triangle', from, ms: index === 3 ? 240 : 60, release: index === 3 ? 200 : 20}))),
    after(180, gain(tremolo(tone({wave: 'triangle', from: 3136, ms: 240, release: 200}), 24),
      0.18)),
  ),
  eat: () => sequence([523, 659, 784].map((from, index) =>
    tone({wave: 'triangle', from, ms: index === 2 ? 90 : 45, release: index === 2 ? 70 : 20}))),
  point: () => sequence([
    tone({wave: 'triangle', from: 659, ms: 70, release: 30}),
    tone({wave: 'triangle', from: 988, ms: 140, release: 110}),
  ]),
  lose: () => mix(
    tone({wave: 'triangle', from: 392, to: 165, ms: 420, release: 220, wobble: 6}),
    gain(tone({wave: 'square', from: 196, to: 82, ms: 380, release: 220, soften: 0.05}), 0.15),
  ),
  drop: () => sequence([
    tone({wave: 'triangle', from: 784, to: 523, ms: 70, release: 30}),
    mix(
      tone({wave: 'triangle', from: 262, to: 196, ms: 130, release: 100}),
      gain(noise({ms: 25, release: 20, soften: 0.2}), 0.25),
    ),
  ]),
  splash: () => mix(
    gain(noise({ms: 320, release: 280, soften: 0.12}), 0.8),
    tone({wave: 'triangle', from: 520, to: 180, ms: 160, release: 120}),
  ),
  sand: () => mix(
    gain(noise({ms: 200, release: 180, soften: 0.06}), 0.7),
    gain(tone({wave: 'triangle', from: 150, to: 90, ms: 90, release: 80}), 0.6),
  ),
  serve: () => tone({wave: 'triangle', from: 260, to: 620, ms: 160, release: 90, wobble: 14}),
  jump: () => tone({wave: 'triangle', from: 330, to: 520, ms: 60, release: 40}),
  warp: () => sequence([
    mix(
      tone({wave: 'square', from: 160, to: 1320, ms: 170, release: 30, soften: 0.12}),
      gain(noise({ms: 170, release: 60, soften: 0.45}), 0.35),
    ),
    sequence([784, 1047].map((from, index) =>
      tone({wave: 'triangle', from, ms: index ? 150 : 60, release: index ? 120 : 20, wobble: 9}))),
  ]),
  hop: () => tone({wave: 'triangle', from: 520, to: 780, ms: 50, release: 35}),
  'shift-up': () => mix(
    gain(tone({wave: 'square', from: 180, to: 240, ms: 40, release: 30, soften: 0.2}), 0.5),
    gain(noise({ms: 25, release: 20, soften: 0.4}), 0.3),
  ),
  'shift-down': () => mix(
    gain(tone({wave: 'square', from: 150, to: 100, ms: 50, release: 40, soften: 0.2}), 0.5),
    gain(noise({ms: 30, release: 25, soften: 0.4}), 0.3),
  ),
  chip: () => sequence([
    tone({wave: 'triangle', from: 988, ms: 30, release: 15}),
    tone({wave: 'triangle', from: 1319, ms: 60, release: 50}),
  ]),
  life: () => sequence([659, 880, 1175].map((from, index) =>
    tone({wave: 'triangle', from, ms: index === 2 ? 140 : 60, release: index === 2 ? 110 : 25}))),
  crash: () => mix(
    noise({ms: 350, release: 280, soften: 0.2}),
    gain(tone({wave: 'square', from: 180, to: 55, ms: 340, release: 260, soften: 0.05}), 0.4),
  ),
  fall: () => mix(
    normalise(recorded(FALL_YELL), 1),
    sequence([silence(FALL_CRASH_MS), normalise(recorded(FALL_CRASH), FALL_CRASH_PEAK)]),
  ),
  'engine-on': () => engineLoop({ring: 0.6, grit: 0.35, smoothing: 0.3}),
  'engine-off': () => engineLoop({ring: 0.15, grit: 0.08, smoothing: 0.1}),
  squeal: () => squealLoop(),
  win: () => sequence([523, 659, 784, 1047].map((from, index) =>
    tone({wave: 'triangle', from, ms: index === 3 ? 320 : 85, release: index === 3 ? 260 : 30,
      wobble: index === 3 ? 5 : 0}))),
}

const grunt = {
  oof: () => voice({ms: 230, release: 120,
    pitch: [[0, 230], [0.3, 250], [1, 160]],
    vowels: [[0, 650, 1150], [1, 380, 850]]}),
  ooh: () => voice({ms: 300, release: 150,
    pitch: [[0, 300], [0.35, 470], [1, 330]],
    vowels: [[0, 420, 950], [1, 330, 800]]}),
  oomph: () => mix(
    voice({ms: 220, release: 90,
      pitch: [[0, 190], [1, 130]],
      vowels: [[0, 600, 1100], [0.55, 520, 1000], [0.62, 260, 1000], [1, 250, 900]]}),
    after(200, gain(noise({ms: 60, release: 50, soften: 0.4}), 0.15)),
  ),
}

const voice = ({ms, release, pitch, vowels}) => {
  const count = samples(ms)
  const source = new Float32Array(count)
  const random = seededRandom(0x0f00d)
  let phase = 0
  for (let i = 0; i < count; i++) {
    const t = i / count
    const jitter = 1 + 0.01 * Math.sin(2 * Math.PI * 5.5 * i / RATE)
    phase = (phase + along(pitch, t)[0] * jitter / RATE) % 1
    source[i] = (1 - 2 * phase) * 0.8 + (random() * 2 - 1) * 0.2
  }
  const shaped = formants(source, (t) => along(vowels, t))
  return shaped.map((value, i) => value * envelope(i, count, release))
}

const along = (points, t) => {
  const next = points.findIndex(([at]) => at >= t)
  if (next <= 0) return points[next < 0 ? points.length - 1 : 0].slice(1)
  const [from, to] = [points[next - 1], points[next]]
  const share = (t - from[0]) / (to[0] - from[0])
  return from.slice(1).map((value, i) => value + (to[i + 1] - value) * share)
}

const formants = (source, track) => {
  const out = new Float32Array(source.length)
  const filters = [{low: 0, band: 0}, {low: 0, band: 0}]
  source.forEach((value, i) => {
    const centres = track(i / source.length)
    out[i] = filters.reduce((total, filter, index) => {
      const tune = 2 * Math.sin(Math.PI * centres[index] / RATE)
      filter.low += tune * filter.band
      filter.band += tune * (value - filter.low - 0.18 * filter.band)
      return total + filter.band * (index ? 0.5 : 1)
    }, 0)
  })
  return out
}

const buzz = ({hz, ms, release, flickerMs}) => {
  const count = samples(ms)
  const random = seededRandom(0xb022)
  const out = new Float32Array(count)
  let phase = 0
  let strength = 1
  for (let i = 0; i < count; i++) {
    if (i % samples(flickerMs / 2) === 0) strength = 0.45 + 0.55 * random()
    phase = (phase + hz * (1 + 0.04 * (random() - 0.5)) / RATE) % 1
    const saw = 1 - 2 * phase
    const hum = Math.sin(2 * Math.PI * 2 * hz * i / RATE) * 0.4
    out[i] = strength * (saw + hum) * envelope(i, count, release)
  }
  return out
}

const crackle = ({ms, perMs, release, seed, soften = 0.8}) => {
  const count = samples(ms)
  const random = seededRandom(seed)
  const out = new Float32Array(count)
  const snap = samples(3)
  for (let i = 0; i < count; i++) {
    if (random() > perMs * 1000 / RATE) continue
    const sign = random() < 0.5 ? -1 : 1
    const size = 0.4 + 0.6 * random()
    let smoothed = 0
    for (let k = 0; k < snap && i + k < count; k++) {
      smoothed += soften * (random() * 2 - 1 - smoothed)
      out[i + k] += sign * size * smoothed * (1 - k / snap)
    }
  }
  return out.map((value, i) => value * envelope(i, count, release))
}

const whoosh = ({ms, release, from, top, to}) => {
  const count = samples(ms)
  const random = seededRandom(0x3005)
  const source = Float32Array.from({length: count}, () => random() * 2 - 1)
  const filter = {low: 0, band: 0}
  return source.map((value, i) => {
    const t = i / count
    const centre = t < 0.3 ? from + (top - from) * t / 0.3 : top + (to - top) * (t - 0.3) / 0.7
    const tune = 2 * Math.sin(Math.PI * centre / RATE)
    filter.low += tune * filter.band
    filter.band += tune * (value - filter.low - 0.6 * filter.band)
    return filter.band * Math.min(0.3 + t / 0.1, 1) * envelope(i, count, release)
  })
}

const thud = ({from, to, ms}) => {
  const count = samples(ms)
  const out = new Float32Array(count)
  let phase = 0
  for (let i = 0; i < count; i++) {
    phase = (phase + (from * (to / from) ** (i / count)) / RATE) % 1
    out[i] = Math.sin(2 * Math.PI * phase) * Math.exp(-5 * i / count) * envelope(i, count, ms / 4)
  }
  return out
}

const spring = ({from, to, ms, release, wobbleHz, depth}) => {
  const count = samples(ms)
  const out = new Float32Array(count)
  let phase = 0
  for (let i = 0; i < count; i++) {
    const t = i / count
    const glide = from * (to / from) ** Math.min(t * 4, 1)
    const wobble = 1 + depth * (1 - t) * Math.sin(2 * Math.PI * wobbleHz * i / RATE)
    phase = (phase + glide * wobble / RATE) % 1
    out[i] = oscillators.triangle(phase) * envelope(i, count, release)
  }
  return out
}

const pops = ({count, everyMs}) => sequence(Array.from({length: count}, (_, index) => mix(
  tone({wave: 'sine', from: 700 + 60 * index, to: 300, ms: 28, release: 22}),
  gain(noise({ms: 12, release: 10, soften: 0.5}), 0.4),
  silence(everyMs),
)))

const tremolo = (part, hz) =>
  part.map((value, i) => value * (0.6 + 0.4 * Math.sin(2 * Math.PI * hz * i / RATE)))

const saturated = (part, drive) => {
  const loudest = part.reduce((most, value) => Math.max(most, Math.abs(value)), 0)
  return loudest ? part.map((value) => Math.tanh(drive * value / loudest)) : part
}

const after = (ms, part) => sequence([silence(ms), part])

const engineLoop = ({ring, grit, smoothing}) => {
  const count = samples(ENGINE_LOOP_MS)
  const period = count / ENGINE_FIRINGS
  const out = new Float32Array(count)
  const random = seededRandom(0x5eed1e55)
  for (let firing = 0; firing < ENGINE_FIRINGS; firing++) {
    const strength = (firing % 2 ? 0.8 : 1) * (0.9 + 0.2 * random())
    const start = Math.round(firing * period)
    for (let i = 0; i < period * 2; i++) {
      const seconds = i / RATE
      const body = Math.exp(-seconds * 60) * Math.sin(2 * Math.PI * 190 * seconds)
      const bark = ring * Math.exp(-seconds * 140) * Math.sin(2 * Math.PI * 520 * seconds)
      const rasp = grit * Math.exp(-seconds * 300) * (random() * 2 - 1)
      out[(start + i) % count] += strength * (body + bark + rasp)
    }
  }
  const rumbled = out.map((value, i) =>
    value + 0.3 * Math.sin(2 * Math.PI * ENGINE_RUMBLE_CYCLES * i / count))
  return withoutOffset(smoothedLoop(rumbled, smoothing))
}

const squealLoop = () => {
  const count = samples(SQUEAL_LOOP_MS)
  const random = seededRandom(0x7e7e5a11)
  const hiss = resonantLoop(Float32Array.from({length: count}, () => random() * 2 - 1),
    {pitch: 1800, damping: 0.08})
  const loudest = hiss.reduce((most, value) => Math.max(most, Math.abs(value)), 0)
  const out = new Float32Array(count)
  let phase = 0
  for (let i = 0; i < count; i++) {
    const turn = i / count
    const pitch = SQUEAL_PITCH * (1 + 0.04 * Math.sin(2 * Math.PI * SQUEAL_WARBLE_CYCLES * turn))
    phase = (phase + pitch / RATE) % 1
    const whistle = Math.sin(2 * Math.PI * phase) + 0.3 * Math.sin(4 * Math.PI * phase)
    const flutter = 0.75 + 0.25 * Math.sin(2 * Math.PI * SQUEAL_FLUTTER_CYCLES * turn)
    out[i] = flutter * (0.35 * whistle + 1.4 * hiss[i] / loudest)
  }
  return out
}

const smoothedLoop = (part, soften) => {
  const out = new Float32Array(part.length)
  let smoothed = 0
  for (let pass = 0; pass < 3; pass++) {
    part.forEach((value, i) => {
      smoothed += soften * (value - smoothed)
      out[i] = smoothed
    })
  }
  return out
}

const resonantLoop = (part, {pitch, damping}) => {
  const out = new Float32Array(part.length)
  const tune = 2 * Math.sin(Math.PI * pitch / RATE)
  let low = 0
  let band = 0
  for (let pass = 0; pass < 3; pass++) {
    part.forEach((value, i) => {
      low += tune * band
      band += tune * (value - low - damping * band)
      out[i] = band
    })
  }
  return out
}

const withoutOffset = (part) => {
  const offset = part.reduce((total, value) => total + value, 0) / part.length
  return part.map((value) => value - offset)
}

const seededRandom = (seed) => {
  let state = seed
  return () => {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0
    return state / 0xffffffff
  }
}

const tone = ({wave, from, to = from, ms, release, wobble = 0, soften = 1}) => {
  const count = samples(ms)
  const out = new Float32Array(count)
  let phase = 0
  let smoothed = 0
  for (let i = 0; i < count; i++) {
    const t = i / count
    const pitch = from * (to / from) ** t * (1 + 0.012 * Math.sin(2 * Math.PI * wobble * i / RATE))
    phase = (phase + pitch / RATE) % 1
    smoothed += soften * (oscillators[wave](phase) - smoothed)
    out[i] = smoothed * envelope(i, count, release)
  }
  return out
}

const noise = ({ms, release, soften}) => {
  const count = samples(ms)
  const out = new Float32Array(count)
  let seed = 0x2545f491
  let smoothed = 0
  for (let i = 0; i < count; i++) {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0
    smoothed += soften * (seed / 0xffffffff * 2 - 1 - smoothed)
    out[i] = smoothed * envelope(i, count, release)
  }
  return out
}

const oscillators = {
  triangle: (phase) => 1 - 4 * Math.abs(phase - 0.5),
  square: (phase) => phase < 0.5 ? 1 : -1,
  sine: (phase) => Math.sin(2 * Math.PI * phase),
}

const envelope = (index, count, releaseMs) => {
  const attack = samples(3)
  const releaseStart = count - samples(releaseMs)
  if (index < attack) return index / attack
  if (index < releaseStart) return 1
  const left = (count - index) / (count - releaseStart)
  return left * left
}

const sequence = (parts) => {
  const out = new Float32Array(parts.reduce((total, part) => total + part.length, 0))
  parts.reduce((offset, part) => {
    out.set(part, offset)
    return offset + part.length
  }, 0)
  return out
}

const mix = (...parts) => {
  const out = new Float32Array(Math.max(...parts.map((part) => part.length)))
  for (const part of parts) part.forEach((value, i) => { out[i] += value })
  return out
}

const recorded = (url) => {
  const file = readFileSync(url)
  const rate = file.readUInt32LE(24)
  const data = file.indexOf('data', 12) + 8
  const source = new Int16Array(file.buffer.slice(file.byteOffset + data,
    file.byteOffset + file.length - (file.length - data) % 2))
  const step = rate / RATE
  return Float32Array.from({length: Math.floor(source.length / step)}, (_, i) => {
    const place = i * step
    const below = Math.floor(place)
    const above = Math.min(below + 1, source.length - 1)
    return (source[below] + (source[above] - source[below]) * (place - below)) / 32768
  })
}

const silence = (ms) => new Float32Array(samples(ms))

const gain = (part, amount) => part.map((value) => value * amount)

const normalise = (part, peak) => {
  const loudest = part.reduce((most, value) => Math.max(most, Math.abs(value)), 0)
  return loudest ? gain(part, peak / loudest) : part
}

const pcm = (part) => Int16Array.from(part, (value) => Math.round(value * 32767))

const cName = (name) => `${name.replaceAll('-', '_')}_samples`

const cArray = (name, samples) => {
  const rows = []
  for (let i = 0; i < samples.length; i += 16) rows.push(`  ${samples.slice(i, i + 16).join(', ')},`)
  return [`static const int16_t ${cName(name)}[] = {`, ...rows, '};', ''].join('\n')
}

const wav = (part) => {
  const samples = pcm(part)
  const data = Buffer.alloc(samples.length * 2)
  samples.forEach((value, i) => data.writeInt16LE(value, i * 2))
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
