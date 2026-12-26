import {test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const node = {dataset: {kind: 'tv'}, classList: {toggle: () => {}}, close: () => {},
  showModal: () => {}}
globalThis.document = {body: {dataset: {view: 'guide'}}, getElementById: () => node,
  querySelector: () => null, querySelectorAll: () => [], createElement: () => ({content: {}})}

const {guideState, openProgramme, programmeSheet, runExtraTimeAction, typeSearch} =
  await import('../web/guide.js')

const event = {id: 5, channel: 'abc', title: 'Bluey', start: 4e9, stop: 4e9 + 1800}
let booked = false
const marked = () => ({...event, ...(booked && {mark: 'scheduled'})})
const guide = () => ({from: 0, to: 1, now: 0, clock: 12, channels: [], events: [marked()]})

globalThis.fetch = async (url, {method}) => {
  if (method === 'POST') {
    booked = true
    return Response.json({result: 'Recording scheduled'})
  }
  if (url.endsWith('favourites')) return Response.json({channels: []})
  return Response.json(url.includes('guide/events') ? marked() : guide())
}

test('a programme booked from the search results shows its mark there', async (t) => {
  t.mock.timers.enable({apis: ['setTimeout']})
  typeSearch('bluey')
  t.mock.timers.tick(250)
  while (!guideState.found) await new Promise((resolve) => setImmediate(resolve))
  const [found] = guideState.found.events
  assert.equal(found.mark, undefined)
  await openProgramme(found)
  programmeSheet.path = 'record'
  await runExtraTimeAction()
  assert.equal(guideState.found.events[0].mark, 'scheduled')
})
