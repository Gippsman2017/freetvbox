import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-games-'))
const games = path.join(work, 'games/files')
const saves = path.join(work, 'games/saves')
const children = []
let base = ''
let token = ''

const nesFile = () => Buffer.concat([Buffer.from([0x4e, 0x45, 0x53, 0x1a, 1, 1]),
  Buffer.alloc(10 + 16384 + 8192)])

const gameBoyFile = () => {
  const rom = Buffer.alloc(32768)
  rom.write('TESTGAME', 0x134)
  let sum = 0
  for (let at = 0x134; at <= 0x14c; at++) sum = (sum - rom[at] - 1) & 0xff
  rom[0x14d] = sum
  return rom
}

const gbaFile = () => {
  const rom = Buffer.alloc(8 * 1024 * 1024)
  rom[0xb2] = 0x96
  return rom
}

const megaDriveFile = () => {
  const rom = Buffer.alloc(512 * 1024)
  rom.write('SEGA MEGA DRIVE', 0x100)
  return rom
}

const discTrack = () => {
  const track = Buffer.alloc(2352 * 16)
  track.fill(0xff, 1, 11)
  return track
}

const paired = (route, options = {}) =>
  fetch(`${base}${route}`, {...options, headers: {Authorization: `Bearer ${token}`}})

const upload = (name, body) =>
  paired(`/api/v1/games/files/${encodeURIComponent(name)}`, {method: 'PUT', body})

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  fs.mkdirSync(games, {recursive: true})
  for (const name of ['.upload-a1B2c3', '.upload-Zz9Yy8', '.kept', 'Kept (World).nes']) {
    fs.writeFileSync(path.join(games, name), nesFile())
  }
  const web = await startWebApp({args: ['--data', data, '--disk', work, '--games', games,
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('a start removes the parts of stopped uploads and keeps every other file', () => {
  assert.deepEqual(fs.readdirSync(games).sort(), ['.kept', 'Kept (World).nes'])
  fs.rmSync(path.join(games, '.kept'))
  fs.rmSync(path.join(games, 'Kept (World).nes'))
})

test('a paired device uploads NES and Game Boy files and sees them listed', async () => {
  const nes = await upload('Thwaite (World).nes', nesFile())
  assert.equal(nes.status, 201)
  const {added, ...uploaded} = await nes.json()
  assert.deepEqual(uploaded, {file: 'Thwaite (World).nes', name: 'Thwaite',
    system: 'NES', bytes: nesFile().length, last_played: 0})
  assert.ok(Math.abs(added - Date.now() / 1000) < 60)
  assert.equal((await upload('Puzzle.gb', gameBoyFile())).status, 201)
  const list = await (await paired('/api/v1/games')).json()
  assert.deepEqual(list.files.map((file) => file.system).sort(), ['Game Boy', 'NES'])
  assert.ok(list.free_bytes > 0)
  assert.ok(list.files.every((file) => file.added > 0 && file.last_played === 0))
  fs.mkdirSync(saves, {recursive: true})
  fs.writeFileSync(path.join(saves, 'Puzzle.gb.sav'), 'battery')
  const played = (await (await paired('/api/v1/games')).json()).files
  assert.ok(played.find((file) => file.file === 'Puzzle.gb').last_played > 0)
  assert.equal(played.find((file) => file.file === 'Thwaite (World).nes').last_played, 0)
  fs.rmSync(path.join(saves, 'Puzzle.gb.sav'))
})

test('uploads refuse other files, path tricks, big files and unpaired devices', async () => {
  assert.equal((await upload('fake.nes', Buffer.alloc(5000, 1))).status, 415)
  assert.equal((await upload('../escape.nes', nesFile())).status, 400)
  assert.equal((await upload('notes.txt', nesFile())).status, 400)
  const huge = await upload('huge.nes', Buffer.alloc(4 * 1024 * 1024 + 1)).catch(() => null)
  assert.ok(!huge || huge.status === 413, 'a file over 4 MB is refused before it is read')
  const unpaired = await fetch(`${base}/api/v1/games/files/a.nes`, {method: 'PUT', body: nesFile()})
  assert.equal(unpaired.status, 401)
  const left = fs.readdirSync(games).filter((name) => name.startsWith('.'))
  assert.deepEqual(left, [], 'no partial upload stays behind')
})

test('uploads cover the newer consoles with their own size limits', async () => {
  const gba = await upload('Big Adventure.gba', gbaFile())
  assert.equal(gba.status, 201, 'an 8 MB GBA file is over the old 4 MB limit but allowed')
  assert.equal((await gba.json()).system, 'Game Boy Advance')
  const megaDrive = await upload('Racer.md', megaDriveFile())
  assert.equal((await megaDrive.json()).system, 'Mega Drive')
  const cue = 'FILE "Disc (Track 1).bin" BINARY\n  TRACK 01 MODE2/2352\n'
  assert.equal((await upload('Disc.cue', Buffer.from(cue))).status, 201)
  const track = await upload('Disc (Track 1).bin', discTrack())
  assert.equal((await track.json()).system, 'PlayStation')
  assert.equal((await upload('Tiny.a26', Buffer.alloc(4096, 0xea))).status, 201)
  assert.equal((await upload('Noise.bin', Buffer.alloc(4096, 7))).status, 415)
  assert.equal((await upload('Nothing.gba', Buffer.alloc(4096))).status, 415)
  const huge = await upload('huge.a26', Buffer.alloc(1024 * 1024 + 1)).catch(() => null)
  assert.ok(!huge || huge.status === 413, 'an Atari file over 1 MB is refused')
  const list = await (await paired('/api/v1/games')).json()
  const names = list.files.map((file) => file.file)
  assert.ok(names.includes('Disc.cue') && !names.includes('Disc (Track 1).bin'),
    'a cue track is listed under its cue only')
  const systems = new Set(list.files.map((file) => file.system))
  for (const name of ['Game Boy Advance', 'Mega Drive', 'PlayStation', 'Atari 2600']) {
    assert.ok(systems.has(name), `${name} is listed`)
  }
})

test('deleting a game removes its file and its saved place', async () => {
  fs.mkdirSync(saves, {recursive: true})
  fs.writeFileSync(path.join(saves, 'Puzzle.gb.state'), 'state')
  fs.writeFileSync(path.join(saves, 'Puzzle.gb.sav'), 'battery')
  assert.equal((await paired('/api/v1/games/files/Puzzle.gb', {method: 'DELETE'})).status, 204)
  assert.ok(!fs.existsSync(path.join(games, 'Puzzle.gb')))
  assert.ok(!fs.existsSync(path.join(saves, 'Puzzle.gb.state')))
  assert.ok(!fs.existsSync(path.join(saves, 'Puzzle.gb.sav')))
  assert.equal((await paired('/api/v1/games/files/Puzzle.gb', {method: 'DELETE'})).status, 404)
})
