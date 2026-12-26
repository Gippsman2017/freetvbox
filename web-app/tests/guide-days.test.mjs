import {beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const node = {dataset: {kind: 'tv'}, classList: {toggle: () => {}}, close: () => {}}
globalThis.document = {body: {dataset: {view: 'guide'}}, getElementById: () => node,
  querySelector: () => null, querySelectorAll: () => [], createElement: () => ({content: {}})}

const {chooseDay, guideState} = await import('../web/guide.js')

const waiting = []
const guideFrom = (url) => {
  const from = Number(/from=(\d+)/.exec(url)[1])
  return {from, to: from + 1, now: from, clock: 12, channels: [], events: []}
}

beforeEach(() => {
  waiting.length = 0
  globalThis.fetch = async (url) => {
    if (url.endsWith('favourites')) return new Response('{"channels":[]}')
    return new Promise((resolve) => waiting.push({guide: guideFrom(url), answer: (status = 200) =>
      resolve(new Response(JSON.stringify(status === 200 ? guideFrom(url) : {error: 'Busy'}),
        {status}))}))
  }
})

test('the guide shows the day of the last tap, also when an earlier day answers later', async () => {
  const taps = [chooseDay(2, null), chooseDay(3, null)]
  const [second, third] = waiting
  third.answer()
  await taps[1]
  second.answer()
  await taps[0]
  assert.equal(guideState.day, 3)
  assert.equal(guideState.guide.from, third.guide.from)
})

test('an earlier day that fails does not empty the day of the last tap', async () => {
  const taps = [chooseDay(4, null), chooseDay(5, null)]
  const [fourth, fifth] = waiting
  fourth.answer(502)
  await taps[0]
  assert.equal(guideState.loading, true)
  fifth.answer()
  await taps[1]
  assert.equal(guideState.guide.from, fifth.guide.from)
})
