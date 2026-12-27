import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {createAppLog, describeError, redact} from '../src/app-log.js'

const WINDOWS_PERSON = {home: 'C:\\Users\\jo smith', name: 'jo smith'}
const clean = (text, person = WINDOWS_PERSON) => redact({text, person})

test('the log has no home folder and no user name', () => {
  assert.equal(clean('C:\\Users\\jo smith\\AppData\\main.mjs'), '~\\AppData\\main.mjs')
  assert.equal(clean('file:///C:/Users/jo%20smith/app/main.mjs:3:1'), 'file:///~/app/main.mjs:3:1')
  assert.equal(clean('c:\\users\\JOSMIT~1\\Temp'), '~\\Temp')
  assert.equal(clean('EPERM for jo smith.'), 'EPERM for <user>.')
  assert.equal(clean('/Users/sam/x and /home/sam/y', {home: '/Users/sam', name: 'sam'}), '~/x and ~/y')
})

test('the log has no address of a box and no MAC', () => {
  assert.equal(clean('connect 192.168.1.20:22 to fe80::1c2:3ff:fe4:5%en0'),
    'connect <address>:22 to <address>')
  assert.equal(clean('00:1A:2b:3c:4d:5e and 00-1a-2b-3c-4d-5e'), '<mac> and <mac>')
})

test('versions, drivers and times stay in the log', () => {
  const text = 'version 0.133.0 on win32 (10.0.19045), Electron 44.10.2, driver 32.0.15.9636 at 08:20:57'
  assert.equal(clean(text), text)
})

test('an error is logged by its name, code and place, with no message', () => {
  const error = Object.assign(new TypeError('password hunter2'), {code: 'E_TEST'})
  assert.match(describeError(error), /^TypeError E_TEST\n\s+at /)
  assert.doesNotMatch(describeError(error), /hunter2/)
  assert.doesNotMatch(describeError('hunter2'), /hunter2/)
})

test('a full log moves to one old file, so the logs stay small', (t) => {
  const folder = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-log-')), 'logs')
  t.after(() => fs.rmSync(path.dirname(folder), {recursive: true, force: true}))
  const log = createAppLog({folder, maxBytes: 1000})
  for (let count = 0; count < 200; count++) log.write(`line ${count}`)
  assert.deepEqual(fs.readdirSync(folder).sort(), ['main.log', 'main.old.log'])
  assert.ok(fs.readdirSync(folder).every((name) => fs.statSync(path.join(folder, name)).size < 1200))
  assert.match(fs.readFileSync(log.filePath, 'utf8'), /line 199\n$/)
})

test('a log that can’t be saved does not stop the app', (t) => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-log-'))
  t.after(() => fs.rmSync(folder, {recursive: true, force: true}))
  fs.writeFileSync(path.join(folder, 'file'), '')
  assert.equal(createAppLog({folder: path.join(folder, 'file')}).write('x'), false)
})
