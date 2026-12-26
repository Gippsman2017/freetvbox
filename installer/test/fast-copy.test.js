import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import {copyFiles, createCopy, escapeBytes, endReceiverCommand, removeOldPartsCommand,
  RECEIVER_PATH}
  from '../src/fast-copy.js'
import {createLiveLine, cutMiddle} from '../src/ui.js'
import {fakeBox} from './fast-copy-fixtures.js'

const receiver = Buffer.from('program')
const timing = {readyMs: 60, silentMs: 60, syncMs: 400}
const filesOf = (...sizes) => sizes.map((size, index) => ({path: `/data/file-${index}`,
  data: crypto.randomBytes(size), mode: index % 2 ? '644' : '755'}))
const arrived = ({box, files}) => files.forEach(({path, data, mode}) => {
  assert.ok(box.files[path].data.equals(data), path)
  assert.equal(box.files[path].mode, mode)
})
const copyWith = async ({files = filesOf(90000, 0, 200000, 5), ...options} = {}) => {
  const {box, shell} = fakeBox(options)
  const events = []
  const notices = []
  await copyFiles({shell, receiver, files, timing, ui: {progress: (event) => events.push(event),
    info: (text) => notices.push(text)}})
  return {box, files, events, notices}
}

test('every file goes through the receiver, and only the receiver goes the slow way', async () => {
  const {box, files} = await copyWith()
  arrived({box, files})
  assert.deepEqual(box.uploads, [RECEIVER_PATH])
  assert.equal(box.streams, 1)
  assert.equal(box.live, 0)
})

test('no byte that telnet reads as a command or a line end goes over the connection', async () => {
  const {box} = await copyWith()
  assert.ok(box.raw.length > 0)
  assert.ok(box.raw.every((data) => [0xff, 0x0d, 0x00].every((byte) => !data.includes(byte))))
  assert.deepEqual([...escapeBytes(Buffer.from([0, 0xff, 0x0d, 0x7d, 0x0a]))],
    [0x7d, 0x20, 0x7d, 0xdf, 0x7d, 0x2d, 0x7d, 0x5d, 0x0a])
})

test('a broken connection starts the receiver again after the last good file', async () => {
  const {box, files} = await copyWith({faults: [{cutAt: 150000}]})
  arrived({box, files})
  assert.equal(box.streams, 2)
  assert.deepEqual(box.uploads, [RECEIVER_PATH, RECEIVER_PATH])
  const cleaning = removeOldPartsCommand({path: RECEIVER_PATH, files})
  assert.deepEqual(box.commands,
    [cleaning, endReceiverCommand({pid: 71, path: RECEIVER_PATH, files}), cleaning])
})

test('a connection that breaks twice leaves the files that are left to the slow way', async () => {
  const {box, files} = await copyWith({faults: [{cutAt: 150000}, {cutAt: 1000}]})
  arrived({box, files})
  assert.deepEqual(box.uploads.slice(2), ['/data/file-2', '/data/file-3'])
  assert.equal(box.live, 0)
})

test('a wrong sum goes to the slow way with no second try', async () => {
  const {box, files, notices} = await copyWith({faults: [{damages: true}]})
  assert.deepEqual(notices, ['The fast copy stopped (sum). The rest goes the slower way.'])
  arrived({box, files})
  assert.deepEqual(box.uploads, [RECEIVER_PATH, ...files.map(({path}) => path)])
})

test('a receiver that does not start and no second connection: the slow way', async () => {
  for (const fault of [{isMute: true}, {noStream: true}]) {
    const {box, files} = await copyWith({faults: [fault]})
    arrived({box, files})
    assert.deepEqual(box.uploads.filter((path) => path !== RECEIVER_PATH), files.map(({path}) => path))
    assert.equal(box.live, 0)
    assert.deepEqual(box.commands,
      [removeOldPartsCommand({path: RECEIVER_PATH, files}), `rm -f ${RECEIVER_PATH}`])
  }
})

test('a box that goes silent in the middle loses the connection, and the copy goes on', async () => {
  const {box, files} = await copyWith({faults: [{goesSilentAt: 100000}]})
  arrived({box, files})
  assert.equal(box.streams, 2)
})

test('a full drive stops the copy at once, with no slow try', async () => {
  const {box, shell} = fakeBox({faults: [{fullAt: '/data/file-1'}]})
  await assert.rejects(copyFiles({shell, receiver, files: filesOf(90000, 90000), timing}),
    {code: 'full', message: /too little free space/})
  assert.deepEqual(box.uploads, [RECEIVER_PATH])
  assert.equal(box.live, 0)
})

test('a control connection that is dead too ends the copy with its error', async () => {
  const dead = Object.assign(new Error('no answer'), {code: 'timeout'})
  const faults = {telnet: () => { throw dead }, ssh: () => ({code: 255, output: '', error: dead})}
  for (const controlFault of Object.values(faults)) {
    const {box, shell} = fakeBox({faults: [{goesSilentAt: 70000}], controlFault})
    const notices = []
    await assert.rejects(copyFiles({shell, receiver, files: filesOf(90000, 90000), timing,
      ui: {info: (text) => notices.push(text)}}), {message: 'The box stopped answering during the copy.',
      code: 'timeout', cause: dead})
    assert.deepEqual(box.uploads, [RECEIVER_PATH])
    assert.equal(box.streams, 1)
    assert.deepEqual(notices, [])
  }
})

test('a drive that is slow to save each file keeps the connection', async () => {
  const {box, files} = await copyWith({files: filesOf(90000, 0, 5), faults: [{syncMs: 150}]})
  arrived({box, files})
  assert.equal(box.streams, 1)
  assert.deepEqual(box.uploads, [RECEIVER_PATH])
})

test('a box that never says that a whole file is saved loses the connection later', async () => {
  const started = Date.now()
  const {box, files} = await copyWith({files: filesOf(90000), faults: [{syncMs: 1500}]})
  arrived({box, files})
  assert.equal(box.streams, 2)
  assert.ok(Date.now() - started >= timing.syncMs)
})

test('the next file waits until the box has saved the one before', async () => {
  const {box, shell} = fakeBox({faults: [{syncMs: 150}]})
  const copying = copyFiles({shell, receiver, files: filesOf(90000, 5), timing})
  await new Promise((resolve) => setTimeout(resolve, 80))
  assert.ok(box.raw.length > 0)
  assert.ok(!Buffer.concat(box.raw).includes('/data/file-1'))
  await copying
})

test('a small copy does not start the receiver', async () => {
  const {box, files} = await copyWith({files: filesOf(50, 400)})
  arrived({box, files})
  assert.deepEqual(box.uploads, ['/data/file-0', '/data/file-1'])
})

test('two batches use one receiver, and the progress counts them together', async () => {
  const {box, shell} = fakeBox()
  const files = filesOf(90000, 10)
  const events = []
  const copy = createCopy({shell, receiver, files, timing, ui: {progress: (event) => events.push(event)}})
  await copy.send([files[0]])
  await copy.send([files[1]])
  copy.close()
  arrived({box, files})
  assert.equal(box.streams, 1)
  assert.deepEqual(events.at(-1), {kind: 'copy', file: '/data/file-1', number: 2, files: 2,
    bytes: 90010, total: 90010})
})

test('the progress never goes back, stays under 11 events a second and ends at the total', async () => {
  const started = Date.now()
  const {events} = await copyWith({files: filesOf(900000, 900000), delayMs: 10,
    faults: [{cutAt: 1200000}, {cutAt: 1000}]})
  const seconds = (Date.now() - started) / 1000
  assert.ok(events.length <= seconds * 10 + 2, `${events.length} events in ${seconds} s`)
  assert.ok(events.every(({bytes}, index) => index === 0 || bytes >= events[index - 1].bytes))
  assert.equal(events.at(-1).bytes, 1800000)
})

test('the live line is one line in a terminal and at most four lines in a log', () => {
  const write = (isTerminal) => {
    const said = []
    const live = createLiveLine({isTerminal, out: {columns: 80, write: (text) => said.push(text)}})
    for (let bytes = 0; bytes <= 1000; bytes += 50) {
      live.show({kind: 'copy', file: `/root/freetvbox/${'long/'.repeat(20)}boot.sh`, number: 1, files: 3, bytes: bytes * 1e4,
        total: 1e7})
    }
    live.clear()
    return said
  }
  const terminal = write(true)
  assert.ok(terminal.every((text) => !text.includes('\n') && text.length < 80))
  assert.match(terminal.at(-2), /100% \(10\.0 of 10\.0 MB\), file 1 of 3: \/root.*….*boot\.sh$/)
  assert.deepEqual(write(false).map((text) => text.trim().slice(0, 4)), ['25% ', '50% ', '75% ', '100%'])
})

test('one live line shows the copy by its bytes and the channel search by its words', () => {
  const said = []
  const {show, clear} = createLiveLine({isTerminal: true, out: {columns: 60, write: (text) => said.push(text)}})
  show({kind: 'signal-search', checked: 4, total: 32, text: 'Checking 205.625 MHz (4 of 32 done). Signal on 3 so far.'})
  show({kind: 'copy', file: '/root/boot.sh', number: 1, files: 2, bytes: 5e6, total: 1e7})
  clear()
  const shown = said.filter((text) => text !== '\r\x1b[2K')
  assert.deepEqual(shown, ['  Checking 205.625 MHz (4 of 32 done). Signal on 3 so far.',
    '  50% (5.0 of 10.0 MB), file 1 of 2: /root/boot.sh'])
  assert.equal(said.length, 4)
})

test('a long file name loses its middle', () => {
  assert.equal(cutMiddle({text: 'short', width: 10}), 'short')
  const cut = cutMiddle({text: '/tmp/sda1/freetvbox/game-art/covers-snake.jpg', width: 24})
  assert.equal(cut.length, 24)
  assert.match(cut, /^\/tmp.*….*snake\.jpg$/)
})
