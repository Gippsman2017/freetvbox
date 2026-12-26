import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {startMcp} from './mcp-client.mjs'

const MOVE = /POST \/recordings\/deleted\//
const PLACES = /GET \/media\/places$/
const CHECK = /POST \/agents\/check$/
const SETTINGS = /GET \/settings$/
let mcp
let agent

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
const seenOf = async (pattern) => (await mcp.seen()).filter((line) => pattern.test(line)).length
const waitForMore = async (pattern, count) => {
  const until = Date.now() + 10000
  while (await seenOf(pattern) < count) {
    assert.ok(Date.now() < until, `${pattern} was not seen ${count} times`)
    await pause(20)
  }
}
const slowly = (path, delay) => mcp.fixBox({path, delay})
const removeKey = () => fetch(`${mcp.box}/agents/${agent.id}`, {method: 'DELETE'})

const changes = [
  {what: 'the switch', change: () => mcp.setAgents('enabled=0'), status: 404, code: 'agents_off'},
  {what: 'the key', change: removeKey, status: 401, code: 'wrong_key'},
  {what: 'the permission', change: () => mcp.setAgents('delete_allowed=0'), status: 200,
    code: 'delete_not_allowed'},
]

before(async () => { mcp = await startMcp() })
beforeEach(async () => {
  await mcp.setAgents('enabled=1&delete_allowed=1')
  agent = await mcp.newKey()
  for (const path of ['/media/places', '/settings', '/streams/check']) await mcp.fixBox({path})
})
after(() => mcp?.stop())

const remove = (recording) => mcp.modern('tools/call',
  {name: 'delete_recording', arguments: {recording_id: recording}})

test('a call that waited for its turn is checked again before it acts', async () => {
  const {recordings} = await mcp.call('list_recordings', {limit: 50})
  const {recording_id: id} = recordings.find((recording) => !recording.protected)
  for (const {what, change, status, code} of changes) {
    await mcp.setAgents('enabled=1&delete_allowed=1')
    agent = await mcp.newKey()
    const before = await seenOf(MOVE)
    await slowly('/media/places', 2000)
    const places = await seenOf(PLACES)
    const slow = Array.from({length: 4}, () =>
      mcp.modern('tools/call', {name: 'list_own_media', arguments: {}}))
    await waitForMore(PLACES, places + 4)
    const checks = await seenOf(CHECK)
    const waiting = remove(id)
    await waitForMore(CHECK, checks + 1)
    await change()
    const answer = await waiting
    await Promise.all(slow)
    assert.equal(answer.status, status, `${what}: ${answer.text}`)
    if (status === 200) assert.equal(JSON.parse(answer.result.content[0].text).code, code)
    assert.equal(await seenOf(MOVE), before, what)
  }
})

test('a delete is checked once more after the list of recordings was read', async () => {
  const {recordings} = await mcp.call('list_recordings', {limit: 50})
  const {recording_id: id} = recordings.find((recording) => !recording.protected)
  for (const {what, change, code} of changes) {
    await mcp.setAgents('enabled=1&delete_allowed=1')
    agent = await mcp.newKey()
    const before = await seenOf(MOVE)
    await slowly('/settings', 1500)
    const reads = await seenOf(SETTINGS)
    const running = remove(id)
    await waitForMore(SETTINGS, reads + 1)
    await change()
    const {result} = await running
    assert.equal(JSON.parse(result.content[0].text).code, code, what)
    assert.equal(await seenOf(MOVE), before, what)
  }
})

test('a stream is not added when the key goes away during the check of its address', async () => {
  await slowly('/streams/check', 1500)
  const running = mcp.call('add_stream',
    {name: 'Night', address: 'https://radio.example/live.mp3'})
  await waitForMore(/POST \/streams\/check$/, 1)
  await removeKey()
  const {code, message} = await running
  assert.equal(code, 'wrong_key', message)
  assert.equal(await seenOf(/POST \/streams\/add/), 0)
})

test('a key that goes away in the middle of a change stops the change', async () => {
  const {programmes} = await mcp.call('search_guide', {text: 'Quiz Night Live', limit: 50})
  const programme = programmes.at(-1)
  const {booked} = await mcp.call('record_programme',
    {programme_id: programmes.at(-2).programme_id})
  const day = new Date(Date.now() + 864e5).toLocaleDateString('sv')
  const cut = [
    ['box', '/schedule/by-time/check', 'record_time_span',
      {channel: 'SBS', start: `${day}T10:00`, end: `${day}T11:00`}, /POST \/schedule\/by-time$/],
    ['recorder', '/api/dvr/entry/grid_upcoming', 'change_booking',
      {booking_id: booked.booking_id, change: 'cancel'}, /tvheadend POST/],
    ['box', '/schedule/by-time/check', 'record_programme',
      {programme_id: programme.programme_id}, /create_by_event/],
    ['box', '/reminders', 'set_reminder',
      {programme_id: programme.programme_id}, /POST \/reminders/],
    ['box', '/favourites', 'change_favourites', {add: ['SBS']}, /PUT \/favourites/],
    ['box', '/agent/state', 'set_power', {state: 'on'}, /power\/wake/],
    ['box', '/agent/state', 'set_power', {sleep_timer_minutes: 60}, /POST \/sleep-timer/],
  ]
  for (const [side, path, name, input, change] of cut) {
    agent = await mcp.newKey()
    const fix = side === 'box' ? mcp.fixBox : mcp.fixRecorder
    const [asked, sent] = [await seenOf(new RegExp(path)), await seenOf(change)]
    await fix({path, delay: 1500})
    const running = mcp.call(name, input)
    await waitForMore(new RegExp(path), asked + 1)
    await removeKey()
    const {code, message} = await running
    await fix({path})
    assert.equal(code, 'wrong_key', `${name} ${JSON.stringify(input)}: ${message}`)
    assert.equal(await seenOf(change), sent, name)
  }
})

test('the volume stops when the switch goes off', async () => {
  const pressed = /key\/volup/
  const before = await seenOf(pressed)
  const running = mcp.call('control_playback', {do: 'volume_up', steps: 5})
  await waitForMore(pressed, before + 2)
  await mcp.setAgents('enabled=0')
  assert.equal((await running).code, 'agents_off')
  assert.ok(await seenOf(pressed) < before + 5)
})

test('each call to the TV names the key, and a removed key gets words of its own', async () => {
  const sent = async () => (await mcp.json(`${mcp.box}/mock/control`)).agentCalls
  await mcp.call('tv_state', {picture: true})
  await mcp.call('play_on_tv', {channel: 'ABC'})
  await mcp.call('control_playback', {do: 'pause'})
  await mcp.call('press_key', {key: 'up'})
  await mcp.call('show_message', {text: 'Hello'})
  await mcp.call('list_recordings')
  await mcp.call('set_power', {state: 'standby'})
  const calls = await sent()
  assert.deepEqual([...new Set(calls.map(({path}) => path))].sort(), ['/agent/key',
    '/agent/message', '/agent/play', '/agent/playback', '/agent/recording-states',
    '/agent/screen.bmp', '/agent/standby', '/agent/state'])
  assert.ok(calls.slice(-8).every(({agent: named}) => named === agent.id), JSON.stringify(calls))
  await mcp.fixBox({path: '/agent/key', status: 401,
    body: {error: 'Words of the box', code: 'wrong_key'}})
  const {code, message} = await mcp.call('press_key', {key: 'up'})
  assert.deepEqual([code, message], ['wrong_key',
    'This key was removed. The person can make a new one in the web app.'])
  await mcp.fixBox({path: '/agent/key'})
})

test('an id that could break the header line is never used', async () => {
  for (const id of ['', 'x', `${'a'.repeat(16)}\r\nX: y`, 'A'.repeat(16), 'a'.repeat(17)]) {
    await mcp.fixBox({path: '/agents/check', status: 200, body: {id, name: 'x'}})
    assert.equal((await mcp.legacy('ping')).status, 503, JSON.stringify(id))
  }
  await mcp.fixBox({path: '/agents/check'})
})
