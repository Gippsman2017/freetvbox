import {test} from 'node:test'
import assert from 'node:assert/strict'
import {createHoldMusic, fadeVolume, holdMusicToggleLabel, loadHoldMusicMuted,
  saveHoldMusicMuted, HOLD_MUSIC_VOLUME, FADE_IN_MS, FADE_OUT_MS} from '../src/renderer/hold-music.js'

const makeHarness = () => {
  const clock = {time: 0, tick: null}
  const audio = {volume: 1, paused: true, loop: false,
    play: async () => { audio.paused = false },
    pause: () => { audio.paused = true }}
  const changes = []
  const music = createHoldMusic({
    makeAudio: () => audio,
    onAudibleChange: (audible) => changes.push(audible),
    schedule: (callback) => { clock.tick = callback; return 1 },
    cancel: () => { clock.tick = null },
    now: () => clock.time
  })
  const advance = (ms) => {
    clock.time += ms
    clock.tick?.()
  }
  return {music, audio, changes, advance}
}

test('the fade moves the volume in a straight line and ends on the target', () => {
  assert.equal(fadeVolume({from: 0, to: 0.3, elapsedMs: 1000, durationMs: 2000}), 0.15)
  assert.equal(fadeVolume({from: 0, to: 0.3, elapsedMs: 2500, durationMs: 2000}), 0.3)
  assert.equal(fadeVolume({from: 0.3, to: 0, elapsedMs: 0, durationMs: 0}), 0)
})

test('the music starts silent, loops, and fades in to 0.3 over 2000 ms', async () => {
  const {music, audio, changes, advance} = makeHarness()
  assert.equal(await music.start(), true)
  assert.equal(audio.loop, true)
  assert.equal(audio.volume, 0)
  assert.deepEqual(changes, [true])
  advance(FADE_IN_MS)
  assert.equal(audio.volume, HOLD_MUSIC_VOLUME)
})

test('stopping fades out over 3000 ms, then pauses', async () => {
  const {music, audio, changes, advance} = makeHarness()
  await music.start()
  advance(FADE_IN_MS)
  music.stop()
  assert.deepEqual(changes, [true, false])
  advance(FADE_OUT_MS / 2)
  assert.ok(audio.volume > 0 && audio.volume < HOLD_MUSIC_VOLUME)
  assert.equal(audio.paused, false)
  advance(FADE_OUT_MS / 2)
  assert.equal(audio.volume, 0)
  assert.equal(audio.paused, true)
})

test('a stop before play settles leaves the music silent', async () => {
  const {music, audio, changes} = makeHarness()
  const started = music.start()
  music.stop()
  assert.equal(await started, false)
  assert.equal(audio.paused, true)
  assert.equal(changes.includes(true), false)
})

test('blocked playback reports not audible', async () => {
  const {music, audio, changes} = makeHarness()
  audio.play = async () => { throw new Error('blocked') }
  assert.equal(await music.start(), false)
  assert.deepEqual(changes, [false])
})

test('the button label names the action', () => {
  assert.equal(holdMusicToggleLabel(true), 'Mute the music')
  assert.equal(holdMusicToggleLabel(false), 'Play the music')
})

test('the mute choice is remembered, and storage errors read as not muted', () => {
  const values = new Map()
  const storage = {getItem: (key) => values.get(key) ?? null, setItem: (key, value) => values.set(key, value)}
  assert.equal(loadHoldMusicMuted(storage), false)
  saveHoldMusicMuted(storage, true)
  assert.equal(loadHoldMusicMuted(storage), true)
  const broken = {getItem: () => { throw new Error('no') }, setItem: () => { throw new Error('no') }}
  assert.equal(loadHoldMusicMuted(broken), false)
  assert.doesNotThrow(() => saveHoldMusicMuted(broken, true))
})
