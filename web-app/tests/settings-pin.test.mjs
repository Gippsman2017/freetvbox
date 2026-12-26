import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import {startMcp} from './mcp-client.mjs'
import {buildWebApp, startWebApp} from './programs.mjs'

const PIN = '4821'
const UUID = 'a'.repeat(32)
const ID = 'b'.repeat(16)

const LOCKED = [
  ['PATCH', 'settings', {clock: 24}],
  ['POST', 'restart'],
  ['POST', 'update/install'],
  ['POST', 'update/revert'],
  ['POST', 'pair/invite'],
  ['POST', 'tvheadend-login'],
  ['POST', 'tvheadend-login/reset'],
  ['DELETE', 'tvheadend-login'],
  ['POST', 'developer/keys', {key: 'ssh-ed25519 AAAA', name: 'x'}],
  ['DELETE', `developer/keys/${ID}`],
  ['POST', 'agents', {name: 'Another app'}],
  ['DELETE', `agents/${ID}`],
  ['POST', 'streams/add', {streams: []}],
  ['POST', 'streams/try', {name: 'x', address: 'http://example.com/a.mp3', radio: true}],
  ['POST', 'streams/change', {id: 'x', name: 'y'}],
  ['POST', 'streams/delete', {id: 'x'}],
  ['POST', 'streams/order', {radio: true, ids: []}],
  ['POST', 'streams/check', {address: 'http://example.com/a.mp3'}],
  ['POST', 'streams/recheck', {id: 'x'}],
  ['POST', 'streams/logo', {id: 'x', picture: ''}],
  ['PUT', 'games/files/test.nes', 'not a game'],
  ['DELETE', 'games/files/test.nes'],
  ['DELETE', `recordings/deleted/${UUID}`],
]

const FREE = [
  ['GET', 'status'], ['GET', 'settings'], ['GET', 'recordings'], ['GET', 'recordings/deleted'],
  ['GET', 'media'], ['GET', 'agents'], ['GET', 'developer'], ['GET', 'text'], ['GET', 'streams'],
  ['GET', 'games'], ['GET', 'guide'], ['GET', 'scheduled'], ['GET', 'parental'],
  ['GET', 'kids-menu'], ['GET', 'settings-lock'], ['GET', 'backup/last'], ['GET', 'audio'],
  ['POST', 'keys/guide'], ['POST', 'power', {state: 'on'}], ['POST', 'watch', {channel: 'x'}],
  ['POST', 'audio', {index: 0}], ['POST', 'sleep-timer', {minutes: 30}], ['DELETE', 'sleep-timer'],
  ['PUT', 'favourites', {channels: []}], ['POST', 'guide/update'], ['POST', 'update/check'],
  ['POST', 'status/check'], ['POST', 'kids-menu/open'], ['DELETE', `recordings/${UUID}`],
  ['POST', `recordings/${UUID}/restore`], ['PATCH', `recordings/${UUID}`, {protected: true}],
]

let mcp
let api
let tablet

const deviceOf = ({port, token, visit}) => async (method, route, body) => {
  const response = await fetch(`http://127.0.0.1:${port}/api/v1/${route}`, {method,
    headers: {'Authorization': `Bearer ${token}`, 'Content-Type': 'application/json',
      ...(visit ? {'X-Freetvbox-Visit': visit} : {})},
    body: body === undefined ? undefined : typeof body === 'string' ? body : JSON.stringify(body)})
  const text = await response.text()
  return {status: response.status, data: text ? JSON.parse(text) : {}}
}

const newToken = async () => execFileSync(await buildWebApp(),
  ['--data', path.join(mcp.work, 'data'), '--new-token', 'device']).toString().trim()

const box = async (route) => (await fetch(`${mcp.box}${route}`)).json()

const setPinOnTv = (pin, turn = 0) => box(`/mock/settings-lock?pin=${pin}&turn=${turn}`)

const boxCalls = async () => (await box('/mock/control')).calls.length

const isLocked = ({status, data}) => status === 403 && data.settings_locked === true

const unlock = (device, pin = PIN) => device('POST', 'settings-lock/unlock', {pin})

before(async () => {
  mcp = await startMcp()
  const {port} = mcp.web
  api = deviceOf({port, token: mcp.token})
  tablet = deviceOf({port, token: await newToken()})
})

after(() => mcp?.stop())

beforeEach(async () => {
  await api('PATCH', 'settings', {keep_deleted_recordings: true})
  await setPinOnTv('')
  await api('POST', 'settings-lock/relock')
  await tablet('POST', 'settings-lock/relock')
})

test('with no PIN set, no route asks', async () => {
  for (const [method, route, body] of [...LOCKED, ...FREE]) {
    const answer = await api(method, route, body)
    assert.ok(!isLocked(answer), `${method} ${route}`)
    assert.notEqual(answer.status, 401)
  }
  assert.deepEqual((await api('GET', 'settings-lock')).data,
    {on: false, wait_seconds: 0, unlocked: true})
})

test('with the lock on, each settings route asks and nothing reaches the box', async () => {
  await setPinOnTv(PIN)
  for (const [method, route, body] of LOCKED) {
    const calls = await boxCalls()
    const answer = await api(method, route, body)
    assert.deepEqual([answer.status, answer.data],
      [403, {error: 'Type the Settings PIN', wait_seconds: 0, settings_locked: true}],
      `${method} ${route}`)
    assert.equal(await boxCalls(), calls, `${method} ${route}`)
  }
  assert.ok(!fs.existsSync(path.join(mcp.work, 'games/test.nes')))
})

test('with the lock on, the remote, guide and recordings never ask', async () => {
  await setPinOnTv(PIN)
  for (const [method, route, body] of FREE) {
    const answer = await api(method, route, body)
    assert.ok(!isLocked(answer), `${method} ${route} ${answer.status}`)
  }
})

test('the PIN opens each settings route for this device only', async () => {
  await setPinOnTv(PIN)
  assert.deepEqual(await unlock(api),
    {status: 200, data: {on: true, wait_seconds: 0, unlocked: true}})
  for (const [method, route, body] of LOCKED) {
    assert.ok(!isLocked(await api(method, route, body)), `${method} ${route}`)
  }
  assert.ok(isLocked(await tablet('POST', 'pair/invite')))
  assert.equal((await tablet('GET', 'settings-lock')).data.unlocked, false)
  await unlock(tablet)
  await api('POST', 'settings-lock/relock')
  assert.ok(isLocked(await api('POST', 'pair/invite')))
  assert.equal((await tablet('POST', 'pair/invite')).status, 200)
})

test('an unlock counts for its own visit, and Forget ends each one', async () => {
  await setPinOnTv(PIN)
  const {port} = mcp.web
  const token = await newToken()
  const [first, second, none] = ['first', 'second', undefined].map((visit) =>
    deviceOf({port, token, visit}))
  await unlock(first)
  assert.equal((await first('POST', 'pair/invite')).status, 200)
  assert.ok(isLocked(await second('POST', 'pair/invite')))
  assert.ok(isLocked(await none('POST', 'pair/invite')))
  await unlock(second)
  await second('POST', 'settings-lock/relock')
  assert.ok(isLocked(await second('POST', 'pair/invite')))
  assert.equal((await first('POST', 'pair/invite')).status, 200)
  assert.equal((await first('POST', 'forget')).status, 200)
  assert.equal((await first('GET', 'settings-lock')).status, 401)
})

test('the app login keeps its password until the PIN', async () => {
  await api('POST', 'tvheadend-login')
  assert.match((await api('GET', 'tvheadend-login')).data.password, /^secret/)
  await setPinOnTv(PIN)
  const {status, data} = await api('GET', 'tvheadend-login')
  assert.deepEqual([status, data.state, 'password' in data], [200, 'on', false])
  await unlock(api)
  assert.match((await api('GET', 'tvheadend-login')).data.password, /^secret/)
  await api('POST', 'settings-lock/relock')
  assert.ok(!('password' in (await api('GET', 'tvheadend-login')).data))
})

test('a PIN of the wrong shape is refused and never reaches the box', async () => {
  await setPinOnTv(PIN)
  const calls = await boxCalls()
  for (const body of [undefined, {}, {pin: 4821}, {pin: '482'}, {pin: '48210'}, {pin: '48a1'}]) {
    assert.equal((await api('POST', 'settings-lock/unlock', body)).status, 400)
  }
  assert.equal(await boxCalls(), calls)
  assert.ok(isLocked(await api('POST', 'restart')))
})

test('wrong PINs share the limit of the box, from two devices too', async () => {
  await setPinOnTv(PIN)
  for (let i = 0; i < 4; i++) {
    const wrong = await unlock(i % 2 ? api : tablet, '1111')
    assert.deepEqual([wrong.status, wrong.data], [403, {error: 'Wrong PIN', wait_seconds: 0}])
  }
  assert.equal((await unlock(api, '1111')).data.wait_seconds, 60)
  const tooSoon = await unlock(tablet)
  assert.deepEqual([tooSoon.status, tooSoon.data.wait_seconds], [429, 60])
  const refused = await api('POST', 'restart')
  assert.deepEqual([isLocked(refused), refused.data.wait_seconds], [true, 60])
})

test('a new PIN on the TV ends each unlock, and the old PIN opens nothing', async () => {
  await setPinOnTv(PIN)
  await unlock(api)
  assert.equal((await api('PATCH', 'settings', {clock: 24})).status, 200)
  await setPinOnTv('1357')
  assert.ok(isLocked(await api('PATCH', 'settings', {clock: 12})))
  assert.equal((await unlock(api)).status, 403)
  assert.equal((await unlock(api, '1357')).status, 200)
  await setPinOnTv('1357', 1)
  assert.ok(isLocked(await api('POST', 'restart')))
})

test('the lock off and on again asks again', async () => {
  await setPinOnTv(PIN)
  await unlock(api)
  await setPinOnTv('')
  assert.equal((await api('POST', 'pair/invite')).status, 200)
  await setPinOnTv(PIN, 1)
  assert.ok(isLocked(await api('POST', 'pair/invite')))
})

test('the device that sets or changes the PIN stays open, and the other one closes', async () => {
  const set = await api('PUT', 'settings-lock', {pin: PIN})
  assert.deepEqual(set.data, {on: true, wait_seconds: 0, unlocked: true})
  assert.equal((await api('PATCH', 'settings', {clock: 24})).status, 200)
  await unlock(tablet)
  const changed = await api('PUT', 'settings-lock', {pin: '1357', old_pin: PIN})
  assert.equal(changed.data.unlocked, true)
  assert.equal((await api('POST', 'restart')).status, 200)
  assert.ok(isLocked(await tablet('POST', 'restart')))
  const off = await api('DELETE', 'settings-lock', {old_pin: '1357'})
  assert.deepEqual(off.data, {on: false, wait_seconds: 0, unlocked: true})
  assert.equal((await tablet('POST', 'restart')).status, 200)
})

test('an open device still needs the current PIN to change or remove the PIN', async () => {
  await setPinOnTv(PIN)
  await unlock(api)
  assert.equal((await api('PUT', 'settings-lock', {pin: '1111'})).status, 403)
  assert.equal((await api('DELETE', 'settings-lock')).status, 403)
  assert.equal((await api('PATCH', 'parental', {rating_limit: 'none'})).status, 403)
  assert.equal((await api('PATCH', 'kids-menu', {opens: 'off'})).status, 403)
})

test('a delete asks for the PIN only when it is for good', async () => {
  const {recordings: [first, second, third]} = (await api('GET', 'recordings')).data
  await setPinOnTv(PIN)
  assert.equal((await api('DELETE', `recordings/${first.uuid}`)).data.moved, first.uuid)
  assert.ok(isLocked(await api('DELETE', `recordings/deleted/${first.uuid}`)))
  assert.equal((await api('POST', `recordings/${first.uuid}/restore`)).status, 200)
  await unlock(api)
  await api('PATCH', 'settings', {keep_deleted_recordings: false})
  await api('POST', 'settings-lock/relock')
  const calls = await boxCalls()
  assert.ok(isLocked(await api('DELETE', `recordings/${second.uuid}`)))
  assert.equal(await boxCalls(), calls)
  await unlock(api)
  assert.notEqual((await api('DELETE', `recordings/${second.uuid}`)).status, 403)
  await api('PATCH', 'settings', {keep_deleted_recordings: true})
  await api('DELETE', `recordings/${third.uuid}`)
  assert.equal((await api('DELETE', `recordings/deleted/${third.uuid}`)).status, 200)
})

test('an AI app changes settings and deletes as before, with the lock on', async () => {
  await setPinOnTv(PIN)
  const {recordings: [recording]} = await mcp.call('list_recordings', {})
  const changed = await mcp.call('change_settings', {clock: 24})
  assert.ok(!changed.failed, JSON.stringify(changed))
  await mcp.setAgents('delete_allowed=1')
  const deleted = await mcp.call('delete_recording', {recording_id: recording.recording_id})
  assert.ok(!deleted.failed, JSON.stringify(deleted))
  await mcp.setAgents('delete_allowed=0')
})

test('a cookie follows the same rule, and a path trick does not open a route', async () => {
  await setPinOnTv(PIN)
  const address = `http://127.0.0.1:${mcp.web.port}/api/v1/`
  const headers = {'Cookie': `ftb_token=${mcp.token}`, 'X-Freetvbox': '1'}
  const post = (route) => fetch(`${address}${route}`, {method: 'POST', headers})
  assert.equal((await post('restart')).status, 403)
  assert.equal((await post('restart?now=1')).status, 403)
  for (const route of ['restart/', 'RESTART', '/restart', 'pair/invite/', 'streams//add',
    'tvheadend-login/', 'tvheadend-login%2freset']) {
    const calls = await boxCalls()
    assert.ok([403, 404].includes((await post(route)).status), route)
    assert.equal(await boxCalls(), calls, route)
  }
})

test('a refused upload still gives its answer to the browser', async () => {
  await setPinOnTv(PIN)
  const answer = await api('PUT', 'games/files/big.sfc', 'x'.repeat(900 * 1024))
  assert.ok(isLocked(answer))
  assert.ok(isLocked(await api('POST', 'streams/logo', {id: 'x', picture: 'A'.repeat(150000)})))
})

test('a restart of the web app ends the unlock, and no answer from the box keeps it shut', async () => {
  await setPinOnTv(PIN)
  await unlock(api)
  const args = ['--data', path.join(mcp.work, 'data'), '--disk', mcp.work]
  const second = await startWebApp({args: [...args, '--freetvboxd-port',
    new URL(mcp.box).port]})
  const alone = await startWebApp({args: [...args, '--freetvboxd-port', '9']})
  try {
    const restarted = deviceOf({port: second.port, token: mcp.token})
    assert.ok(isLocked(await restarted('POST', 'restart')))
    const noBox = deviceOf({port: alone.port, token: mcp.token})
    assert.equal((await noBox('POST', 'pair/invite')).status, 502)
    assert.equal((await noBox('DELETE', `recordings/${UUID}`)).status, 502)
  } finally {
    second.child.kill()
    alone.child.kill()
  }
})

test('a paired device gets no picture of a PIN or pairing page on the TV', async () => {
  assert.equal((await api('GET', 'screen.bmp')).status, 200)
  await box('/mock/private-page?on=1')
  const {status, data} = await api('GET', 'screen.bmp')
  await box('/mock/private-page?on=0')
  assert.deepEqual([status, data.error],
    [409, 'No picture while a PIN or pairing code is on the TV'])
})
