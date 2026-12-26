import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const LIVE_COMMENT = 'Freetvbox: live channels for players on the home network'
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-satip-'))
const restartMark = path.join(work, 'tvheadend-restarted')
const children = []
let mockTvheadend = ''
let tvheadendPort = 0
let freetvboxdPort = 0

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const satipState = async () => (await fetch(`${mockTvheadend}/mock/satip`)).json()

const waitForState = async (ready) => {
  const deadline = Date.now() + 20000
  while (Date.now() < deadline) {
    try {
      const state = await satipState()
      if (ready(state)) return state
    } catch {}
    await pause(50)
  }
  throw new Error('The SAT>IP set-up did not finish')
}

const liveEntries = (state) => state.access.filter((entry) => entry.comment === LIVE_COMMENT)

const startSatipWebApp = async () => {
  const {child} = await startWebApp({env: {MOCK_SUBSCRIPTIONS: 'none'}, args: [
    '--data', path.join(work, 'data'),
    '--disk', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort), '--tvheadend-restart', `touch ${restartMark}`]})
  children.push(child)
  return child
}

before(async () => {
  const mock = await startMock({env: {MOCK_SUBSCRIPTIONS: 'none'}, readyMs: 20000})
  children.push(mock.child)
  ;({tvheadendPort, freetvboxdPort} = mock)
  mockTvheadend = `http://127.0.0.1:${tvheadendPort}`
  await waitForState(() => true)
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('the web app turns on the SAT>IP channel list for players on the home network', async () => {
  await startSatipWebApp()
  const state = await waitForState((now) => liveEntries(now).length === 1)
  assert.equal(state.serverName, 'Freetvbox Live TV')
  assert.equal(state.rtspPort, 9983)
  assert.equal(state.networks[0].satip_source, 1)
  const [entry] = liveEntries(state)
  assert.equal(entry.username, '*')
  assert.equal(entry.prefix, '192.168.1.0/24,10.0.0.0/8')
  assert.deepEqual(entry.streaming, ['basic'])
  assert.deepEqual(entry.dvr, [])
  assert.deepEqual(entry.change, ['change_rights'])
  assert.equal(entry.admin, false)
  assert.equal(entry.webui, false)
})

test('TVHeadend restarts once while only the guide grab runs', async () => {
  for (let i = 0; i < 100 && !fs.existsSync(restartMark); i++) await pause(50)
  assert.ok(fs.existsSync(restartMark))
})

test('a second start changes nothing that is already set', async () => {
  const before = await satipState()
  fs.rmSync(restartMark)
  const second = await startSatipWebApp()
  await pause(500)
  second.kill()
  const now = await satipState()
  assert.deepEqual(now.posts, before.posts)
  assert.equal(fs.existsSync(restartMark), false)
  assert.equal(liveEntries(now).length, 1)
})
