import {beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

globalThis.document = {getElementById: () => null, querySelector: () => null,
  querySelectorAll: () => [], createElement: () => ({content: {}})}

const {findNextAiring, nextAirings, recordNextAiring} = await import('../web/stores/next-airings.js')

const FIRST = {event_id: 10, start: 5000, stop: 6000, channel: 'ABC', channel_uuid: 'abc',
  scheduled: false}
let onBox
let booked

beforeEach(() => {
  onBox = FIRST
  booked = []
  globalThis.fetch = async (url, {method}) => {
    if (method === 'GET' && url.endsWith('/next-airing')) {
      return onBox ? Response.json(onBox) : Response.json({error: 'No later airing'}, {status: 404})
    }
    const event = Number(/events\/(\d+)\/record/.exec(url)?.[1])
    if (!event) return Response.json({recordings: []})
    if (event !== onBox?.event_id) {
      return Response.json({error: 'That programme is no longer in the guide'}, {status: 404})
    }
    booked.push(event)
    return Response.json({result: 'Recording scheduled'})
  }
})

test('the next airing is booked also after the recorder gave it a new number', async () => {
  await findNextAiring('one')
  onBox = {...FIRST, event_id: 77}
  await recordNextAiring('one')
  assert.deepEqual(booked, [77])
  assert.equal(nextAirings.one, undefined)
})

test('an airing at another time is shown on the button first, not booked', async () => {
  await findNextAiring('two')
  onBox = {...FIRST, event_id: 78, start: 90000, stop: 91000}
  await assert.rejects(recordNextAiring('two'), {status: 404})
  assert.deepEqual(booked, [])
  assert.equal(nextAirings.two.start, 90000)
})

test('the button goes when no airing is left, or a series records it already', async () => {
  await findNextAiring('three')
  onBox = null
  await assert.rejects(recordNextAiring('three'), {status: 404})
  assert.equal(nextAirings.three, undefined)
  onBox = FIRST
  await findNextAiring('four')
  onBox = {...FIRST, event_id: 79, scheduled: true}
  await assert.rejects(recordNextAiring('four'), {status: 404})
  assert.deepEqual([nextAirings.four, booked], [undefined, []])
})
