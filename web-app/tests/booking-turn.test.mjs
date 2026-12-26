import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {startMcp} from './mcp-client.mjs'

const RULES = '/api/dvr/autorec/grid'
const UPCOMING = '/api/dvr/entry/grid_upcoming'
const DAY = 86400
let mcp
let events

const slowly = (path, delay) => mcp.fixRecorder({path, delay})

const post = async (route, body = {}) => {
  const started = Date.now()
  const response = await fetch(`${mcp.base}/api/v1/${route}`, {method: 'POST',
    headers: {Authorization: `Bearer ${mcp.token}`, 'Content-Type': 'application/json'},
    body: JSON.stringify(body)})
  return {status: response.status, answer: await response.json(), took: Date.now() - started}
}

const rulesNamed = async (title) => (await mcp.json(`${mcp.recorder}${RULES}`)).entries
  .filter(({name}) => name === title).length

const recordingsOf = async (id) => (await mcp.json(`${mcp.recorder}${UPCOMING}`)).entries
  .filter(({broadcast}) => broadcast === id).length

before(async () => {
  mcp = await startMcp()
  const {entries} = await mcp.json(`${mcp.recorder}/api/epg/events/grid?limit=5000`)
  events = entries.filter(({start, channelNumber, title}) => title === 'Quiz Night Live' &&
    start > Date.now() / 1000 + DAY && Number(channelNumber) < 28)
})
beforeEach(async () => {
  await mcp.newKey()
  for (const path of [RULES, UPCOMING]) await mcp.fixRecorder({path})
})
after(() => mcp?.stop())

test('agents and the family that book one showing at the same time make one recording', async () => {
  const [event] = events
  const input = {programme_id: `${event.channelUuid}:${event.start}`}
  await slowly(UPCOMING, 60)
  const [answers, family] = await Promise.all([
    Promise.all(Array.from({length: 3}, () => mcp.call('record_programme', input))),
    Promise.all(Array.from({length: 2}, () => post(`guide/events/${event.eventId}/record`))),
  ])
  await mcp.fixRecorder({path: UPCOMING})
  assert.equal(await recordingsOf(event.eventId), 1)
  assert.ok(answers.every(({booked}) => booked))
  const made = answers.filter((answer) => !answer.already_booked).length +
    family.filter(({status}) => status === 200).length
  assert.equal(made, 1)
  assert.ok(family.every(({status}) => status === 200 || status === 409))
})

test('one series rule, one title and one word are made once', async () => {
  const [, {title, eventId, channelUuid, start}] = events
  await slowly(RULES, 60)
  const four = (run) => Promise.all(Array.from({length: 4}, run))
  const statuses = (answers) => answers.map(({status}) => status).sort()
  const series = await Promise.all([
    ...Array.from({length: 2}, () => post(`guide/events/${eventId}/record-series`)),
    ...Array.from({length: 2}, () => mcp.call('record_programme',
      {programme_id: `${channelUuid}:${start}`, scope: 'series'})),
  ])
  assert.ok(series.every(({booked, status}) => booked || [200, 409].includes(status)))
  assert.equal(await rulesNamed(title), 1)
  const waits = await four(() => mcp.call('record_programme',
    {title: 'Owl Parade', scope: 'when_shown'}))
  assert.equal(waits.filter((answer) => answer.already_booked).length, 3)
  assert.equal(await rulesNamed('Owl Parade'), 1)
  assert.deepEqual(statuses(await four(() => post('watchlist', {title: 'Fox Parade'}))),
    [200, 409, 409, 409])
  assert.equal(await rulesNamed('Fox Parade'), 1)
  assert.deepEqual(statuses(await four(() => post('watchlist', {words: 'comet'}))),
    [200, 409, 409, 409])
})

test('a slow recorder ends the wait, and the rest of the web app goes on', async () => {
  await slowly(RULES, 7000)
  const first = Array.from({length: 7}, (_, index) =>
    post('watchlist', {title: `Slow Show ${index}`}))
  await new Promise((resolve) => setTimeout(resolve, 500))
  const started = Date.now()
  const page = await fetch(`${mcp.base}/api/v1/status`,
    {headers: {Authorization: `Bearer ${mcp.token}`}})
  assert.equal(page.status, 200)
  assert.ok(Date.now() - started < 2000)
  const answers = await Promise.all(first)
  const busy = answers.filter(({status}) => status === 503)
  assert.equal(busy.length, 6)
  assert.ok(busy.every(({answer, took}) => answer.error === 'The recorder is not ready yet' &&
    took < 6500))
  assert.ok(busy.filter(({took}) => took < 2000).length >= 2)
  await mcp.fixRecorder({path: RULES})
  assert.equal((await post('watchlist', {title: 'Quick Show'})).status, 200)
})
