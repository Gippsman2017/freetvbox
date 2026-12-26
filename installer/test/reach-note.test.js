import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {createNote} from '../src/reach-note.js'

const ADDRESS = '10.204.236.91'

const makeNote = (setting = {}) => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'reach-note-'))
  test.after(() => fs.rmSync(folder, {recursive: true, force: true}))
  const file = path.join(folder, 'state', 'second-address.json')
  const state = {isShown: true}
  const note = createNote({file, helperWaitMs: 50, hasAddress: () => state.isShown,
    isRunning: () => false, ...setting})
  return {note, file, state}
}

test('the note has the card, the address and the time, for this person only', async () => {
  const {note, file} = makeNote({now: () => Date.parse('2026-12-24T01:02:03Z')})
  await note.write({card: 'en0', address: ADDRESS})
  assert.deepEqual(JSON.parse(fs.readFileSync(file, 'utf8')), {card: 'en0', address: ADDRESS,
    added: '2026-12-24T01:02:03.000Z', installer: process.pid})
  assert.equal(fs.statSync(file).mode & 0o777, 0o600)
})

test('an address that stayed is told each time, and the note goes with the address', async () => {
  const {note, file, state} = makeNote()
  await note.write({card: 'en0', address: ADDRESS})
  assert.equal(await note.leftover(), ADDRESS)
  assert.equal(await note.leftover(), ADDRESS)
  state.isShown = false
  assert.equal(await note.leftover(), null)
  assert.equal(fs.existsSync(file), false)
})

test('an address that the helper takes away in time is not told', async () => {
  const {note, state} = makeNote({helperWaitMs: 2000})
  await note.write({card: 'en0', address: ADDRESS})
  setTimeout(() => { state.isShown = false }, 100)
  assert.equal(await note.leftover(), null)
})

test('another installer that still runs keeps its note, but not for ever', async () => {
  const later = {ms: 0}
  const {note, file} = makeNote({isRunning: () => true, now: () => Date.now() + later.ms})
  await note.write({card: 'en0', address: ADDRESS})
  const text = fs.readFileSync(file, 'utf8')
  fs.writeFileSync(file, text.replace(`"installer": ${process.pid}`, '"installer": 1'))
  assert.equal(await note.leftover(), null)
  assert.equal(fs.existsSync(file), true)
  assert.deepEqual(await note.current(), {card: 'en0', address: ADDRESS, isBusy: true})
  later.ms = 121000
  assert.equal(await note.leftover(), ADDRESS)
})

test('an old address keeps its note only while it is on the computer', async () => {
  const {note, file, state} = makeNote()
  await note.keep(null)
  assert.equal(fs.existsSync(file), false)
  await note.keep({card: '16', address: ADDRESS})
  assert.deepEqual(await note.current(), {card: '16', address: ADDRESS, isBusy: false})
  state.isShown = false
  assert.equal(await note.current(), null)
  await note.keep({card: '16', address: ADDRESS})
  assert.equal(fs.existsSync(file), false)
})

test('a damaged or changed note is dropped and names nothing', async () => {
  for (const text of ['{', '{}', '{"address":"192.168.1.20"}', '{"address":"10.1.2.3 <b>"}', 'null',
    '{"address":{"toString":1}}', '{"address":["10.1.2.3"]}',
    '{"address":"10.1.2.3","card":{"toString":1},"added":"2026-12-24"}',
    '{"address":"10.1.2.3","card":"en0","added":{"valueOf":1,"toString":1}}']) {
    const {note, file} = makeNote()
    fs.mkdirSync(path.dirname(file), {recursive: true})
    fs.writeFileSync(file, text)
    assert.equal(await note.leftover(), null)
    assert.equal(fs.existsSync(file), false)
  }
})

test('an error while the note is read never stops the command', async () => {
  const {note} = makeNote({hasAddress: () => { throw new Error('no list of addresses') }})
  await note.write({card: 'en0', address: ADDRESS})
  assert.equal(await note.current(), null)
  assert.equal(await note.leftover(), null)
})

test('a folder that cannot be written does not stop the install', async () => {
  const {note, file} = makeNote()
  fs.writeFileSync(path.dirname(file), 'a file in the way')
  await note.write({card: 'en0', address: ADDRESS})
  assert.equal(await note.leftover(), null)
})
