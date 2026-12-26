import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import './vue-runtime.mjs'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const {appLoginStateText, hasAppLogin} = await import('../web/app-login.js')

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-app-login-'))
const children = []
let base = ''
let token = ''

const call = (method, route) => fetch(`${base}${route}`, {method,
  headers: {Authorization: `Bearer ${token}`, 'X-Freetvbox': '1'}})

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('app login: off by default, with no password in the reply', async () => {
  const response = await call('GET', '/api/v1/tvheadend-login')
  assert.equal(response.status, 200)
  assert.equal(response.headers.get('cache-control'), 'no-store')
  assert.deepEqual(await response.json(), {state: 'off', address: 'http://192.168.1.23:9981'})
})

test('app login: on, reset and off relay to freetvboxd', async () => {
  const on = await (await call('POST', '/api/v1/tvheadend-login')).json()
  assert.equal(on.state, 'on')
  assert.equal(on.username, 'apps')
  const reset = await (await call('POST', '/api/v1/tvheadend-login/reset')).json()
  assert.notEqual(reset.password, on.password)
  const off = await (await call('DELETE', '/api/v1/tvheadend-login')).json()
  assert.equal(off.state, 'off')
  assert.equal(off.password, undefined)
})

test('app login: unpaired devices get nothing', async () => {
  const response = await fetch(`${base}/api/v1/tvheadend-login`)
  assert.equal(response.status, 401)
})

test('app login: unknown methods are refused', async () => {
  assert.equal((await call('PUT', '/api/v1/tvheadend-login')).status, 404)
  assert.equal((await call('GET', '/api/v1/tvheadend-login/reset')).status, 404)
})

test('app login text: each state reads as what the viewer can do', () => {
  assert.match(appLoginStateText({state: 'off'}), /^Apps such as Freetvarr/)
  assert.match(appLoginStateText({state: 'on', password: 'x'}), /home network only/)
  assert.match(appLoginStateText({state: 'on'}), /type the PIN/)
  assert.match(appLoginStateText({state: 'changed'}), /changed in TVHeadend/)
  assert.match(appLoginStateText({state: 'failed'}), /turn it on again/)
  assert.equal(appLoginStateText(null), 'No response from the box.')
})

test('app login details show only with a password', () => {
  assert.equal(hasAppLogin({state: 'on', password: 'x'}), true)
  assert.equal(hasAppLogin({state: 'changed', password: 'x'}), true)
  assert.equal(hasAppLogin({state: 'on'}), false)
  assert.equal(hasAppLogin({state: 'off', password: 'x'}), false)
})
