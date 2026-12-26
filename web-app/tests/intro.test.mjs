import {test} from 'node:test'
import assert from 'node:assert/strict'
import {INTRO_DAY_KEY, INTRO_SESSION_KEY, localDay, readIntroMemory, rememberIntroPlayed,
  shouldPlayIntro} from '../web/intro.js'

const today = '2026-12-13'
const fresh = {reducedMotion: false, hidden: false, playedThisSession: false, lastPlayedOn: null,
  today}

const memoryStore = () => {
  const values = new Map()
  return {getItem: (key) => values.get(key) ?? null, setItem: (key, value) => values.set(key, value)}
}

test('The intro plays on a first visit', () => {
  assert.equal(shouldPlayIntro(fresh), true)
})

test('A reload in the same tab on the same day skips the intro', () => {
  assert.equal(shouldPlayIntro({...fresh, playedThisSession: true, lastPlayedOn: today}), false)
})

test('The intro plays again on a new day or in a new tab', () => {
  assert.equal(shouldPlayIntro({...fresh, playedThisSession: true, lastPlayedOn: '2026-12-12'}),
    true)
  assert.equal(shouldPlayIntro({...fresh, lastPlayedOn: today}), true)
})

test('Reduced motion or a hidden page skips the intro', () => {
  assert.equal(shouldPlayIntro({...fresh, reducedMotion: true}), false)
  assert.equal(shouldPlayIntro({...fresh, hidden: true}), false)
})

test('The played marks are stored and read back', () => {
  const local = memoryStore()
  const session = memoryStore()
  const storage = {local: () => local, session: () => session}
  rememberIntroPlayed({...storage, today})
  assert.equal(local.getItem(INTRO_DAY_KEY), today)
  assert.equal(session.getItem(INTRO_SESSION_KEY), '1')
  assert.deepEqual(readIntroMemory(storage), {playedThisSession: true, lastPlayedOn: today})
})

test('Blocked storage reads as never played', () => {
  const blocked = () => { throw new Error('blocked') }
  assert.deepEqual(readIntroMemory({local: blocked, session: blocked}),
    {playedThisSession: false, lastPlayedOn: null})
  assert.doesNotThrow(() => rememberIntroPlayed({local: blocked, session: blocked, today}))
})

test('The local day uses the local calendar date', () => {
  assert.equal(localDay(new Date(2026, 0, 5, 23, 59)), '2026-01-05')
})
