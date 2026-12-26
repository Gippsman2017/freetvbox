import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-invite-'))
const children = []
let base = ''
let webPort = 0
let token = ''
let freetvboxd = ''

const invite = (headers = {'Authorization': `Bearer ${token}`}) =>
  fetch(`${base}/api/v1/pair/invite`, {method: 'POST', headers})

const redeem = (pin, headers = {'X-Freetvbox': '1'}) => fetch(`${base}/api/v1/pair`, {
  method: 'POST', headers: {'Content-Type': 'application/json', ...headers},
  body: JSON.stringify({pin, name: 'test'})})

const startPairing = (headers = {'X-Freetvbox': '1'}) =>
  fetch(`${base}/api/v1/pair/start`, {method: 'POST', headers})

const shownPin = async () => (await (await fetch(`${freetvboxd}/mock/pin`)).json()).pin

const inviteWithHost = (host) => new Promise((resolve, reject) => {
  const socket = net.connect(webPort, '127.0.0.1', () => socket.write(
    `POST /api/v1/pair/invite HTTP/1.1\r\nHost: ${host}\r\n` +
    `Authorization: Bearer ${token}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n`))
  let reply = ''
  socket.on('data', (chunk) => { reply += chunk })
  socket.on('end', () => resolve(JSON.parse(reply.slice(reply.indexOf('\r\n\r\n') + 4))))
  socket.on('error', reject)
})

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  freetvboxd = `http://127.0.0.1:${freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  webPort = web.port
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('invite needs the pairing token', async () => {
  const response = await invite({})
  assert.equal(response.status, 401)
})

test('invite by cookie needs the X-Freetvbox header', async () => {
  const response = await invite({'Cookie': `ftb_token=${token}`})
  assert.equal(response.status, 403)
  const allowed = await invite({'Cookie': `ftb_token=${token}`, 'X-Freetvbox': '1'})
  assert.equal(allowed.status, 200)
})

test('invite returns a code and a link and shows nothing on the TV', async () => {
  const response = await invite()
  assert.equal(response.status, 200)
  const body = await response.json()
  assert.match(body.code, /^\d{6}$/)
  assert.equal(body.expires_in, 120)
  assert.equal(body.link, `http://127.0.0.1:${webPort}/#pair=${body.code}`)
  assert.equal(await shownPin(), '')
})

test('an invite code pairs a new device once', async () => {
  const {code} = await (await invite()).json()
  const paired = await redeem(code)
  assert.equal(paired.status, 200)
  assert.match((await paired.json()).token, /^[0-9a-f]{64}$/)
  const again = await redeem(code)
  assert.equal(again.status, 409)
  assert.equal((await again.json()).error,
    'No code is waiting. Show a code on the TV, or get a new code from a paired device')
})

test('a new invite replaces the last one', async () => {
  const first = (await (await invite()).json()).code
  let second = first
  while (second === first) second = (await (await invite()).json()).code
  assert.equal((await redeem(first)).status, 401)
  assert.equal((await redeem(second)).status, 200)
})

test('an invite hides a code showing on the TV, and a TV code replaces an invite', async () => {
  assert.equal((await startPairing()).status, 202)
  const tvCode = await shownPin()
  assert.match(tvCode, /^\d{6}$/)
  const {code} = await (await invite()).json()
  assert.equal(await shownPin(), '')
  assert.equal((await redeem(tvCode === code ? '000000' : tvCode)).status, 401)
  assert.equal((await startPairing()).status, 202)
  const replacement = await shownPin()
  assert.equal((await redeem(replacement)).status, 200)
})

test('the link uses only a valid Host header', async () => {
  const good = await inviteWithHost('freetvbox.lan:8080')
  assert.equal(good.link, `http://freetvbox.lan:8080/#pair=${good.code}`)
  const bracketed = await inviteWithHost('[fd7a:115c::1]')
  assert.equal(bracketed.link, `http://[fd7a:115c::1]/#pair=${bracketed.code}`)
  for (const host of ['a..b', '-bad.lan', 'freetvbox.lan:99999', ':::', '[[', 'box:', '[zz::1]']) {
    const body = await inviteWithHost(host)
    assert.match(body.code, /^\d{6}$/)
    assert.equal(body.link, undefined, host)
  }
})

test('pairing without the X-Freetvbox header shows no code and counts no try', async () => {
  const {code} = await (await invite()).json()
  const started = await startPairing({})
  assert.equal(started.status, 403)
  assert.equal((await started.json()).error, 'Missing X-Freetvbox header')
  assert.equal(await shownPin(), '')
  for (let i = 0; i < 6; i++) assert.equal((await redeem('000000', {})).status, 403)
  assert.equal((await redeem(code)).status, 200)
})

test('invite refuses while wrong codes lock pairing', async () => {
  const {code} = await (await invite()).json()
  const wrong = code === '000000' ? '111111' : '000000'
  for (let i = 0; i < 5; i++) await redeem(wrong)
  const response = await invite()
  assert.equal(response.status, 429)
})
