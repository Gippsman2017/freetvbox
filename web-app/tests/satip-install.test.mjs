import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-satip-install-'))
const restartMark = path.join(work, 'tvheadend-restarted')
const pending = path.join(work, 'tvheadend-setup.pending')
const done = path.join(work, 'tvheadend-setup.done')
const children = []
let mockTvheadend = ''

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const waitFor = async (check, tries = 100) => {
  for (let i = 0; i < tries; i++) {
    try {
      if (await check()) return true
    } catch {}
    await pause(100)
  }
  return false
}

before(async () => {
  const mock = await startMock({env: {MOCK_SUBSCRIPTIONS: 'none'}, readyMs: 10000})
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  mockTvheadend = `http://127.0.0.1:${tvheadendPort}`
  fs.writeFileSync(pending, '')
  const web = await startWebApp({env: {MOCK_SUBSCRIPTIONS: 'none'}, args: [
    '--data', path.join(work, 'data'), '--disk', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort), '--tvheadend-restart', `touch ${restartMark}`,
    '--setup-markers', work]})
  children.push(web.child)
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('TVHeadend does not restart while the installer is still setting up', async () => {
  const configured = await waitFor(async () =>
    (await (await fetch(`${mockTvheadend}/mock/satip`)).json()).rtspPort === 9983)
  assert.ok(configured)
  await pause(1500)
  assert.equal(fs.existsSync(restartMark), false)
})

test('TVHeadend restarts once the installer writes the done marker', async () => {
  fs.writeFileSync(done, '')
  assert.ok(await waitFor(() => fs.existsSync(restartMark), 150))
})
