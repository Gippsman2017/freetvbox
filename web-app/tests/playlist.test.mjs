import {test} from 'node:test'
import assert from 'node:assert/strict'
import {PLAYLIST_BYTES, nameFromAddress, playlistOf} from '../web/playlist.js'

const names = (text) => playlistOf(text).streams.map(({name}) => name)
const addresses = (text) => playlistOf(text).streams.map(({address}) => address)

test('an M3U playlist gives names, addresses and the kind', () => {
  const {streams, total} = playlistOf('\ufeff#EXTM3U\r\n' +
    '#EXTINF:-1 tvg-name="x" group-title="Radio, local",Harbour FM\r\nhttps://a.example/live\r\n' +
    '#EXTINF:-1 tvg-name="City Live" radio="false",\r\n#EXTVLCOPT:x\r\n' +
    'http://b.example/live.m3u8\r\nhttp://www.c.example/one.mp3?x=1\r\n')
  assert.equal(total, 3)
  assert.deepEqual(streams, [
    {address: 'https://a.example/live', name: 'Harbour FM', radio: true},
    {address: 'http://b.example/live.m3u8', name: 'City Live', radio: false},
    {address: 'http://www.c.example/one.mp3?x=1', name: 'c.example', radio: true},
  ])
})

test('a PLS playlist gives radio streams', () => {
  assert.deepEqual(playlistOf('[playlist]\nFile2=http://b.example/2\nTitle1=One, two\n' +
    'File1=http://a.example/1\nTitle3=No file\nNumberOfEntries=3\n').streams, [
    {address: 'http://b.example/2', name: 'b.example', radio: true},
    {address: 'http://a.example/1', name: 'One, two', radio: true},
  ])
})

test('other schemes, relative paths and broken lines stay out', () => {
  assert.deepEqual(addresses(['file:///etc/passwd', 'rtsp://a.example/', 'C:\\music\\a.mp3',
    '../a.mp3', 'javascript:alert(1)', 'data:text/html,x', 'pipe:id', 'udp://239.0.0.1:1',
    'http://', 'http://a b/', 'http://a.example/"x', 'http://a.example/<x>',
    `http://a.example/${'x'.repeat(1025)}`, 'http://ok.example/1'].join('\n')),
  ['http://ok.example/1'])
})

test('the same address shows once', () => {
  assert.deepEqual(names('#EXTINF:-1,One\nhttp://a.example/1\n#EXTINF:-1,Two\nhttp://a.example/1'),
    ['One'])
})

test('a name loses control marks and keeps at most 63 bytes', () => {
  const [name] = names(`#EXTINF:-1,a\u0007b\u202ec  d\nhttp://a.example/1`)
  assert.equal(name, 'a b c d')
  const [long] = names(`#EXTINF:-1,${'é'.repeat(80)}\nhttp://a.example/1`)
  assert.equal(long, 'é'.repeat(31))
})

test('a very long name is cut at once', () => {
  const started = performance.now()
  const [plain] = names(`#EXTINF:-1,${'a'.repeat(900000)}\nhttp://a.example/1`)
  const [wide] = names(`#EXTINF:-1,${'\u{1f3b5}'.repeat(200000)}\nhttp://a.example/1`)
  assert.equal(plain, 'a'.repeat(63))
  assert.equal(wide, '\u{1f3b5}'.repeat(15))
  assert.ok(performance.now() - started < 3000)
})

test('the part from # makes no other address', () => {
  assert.deepEqual(names('#EXTINF:-1,One\nhttp://a.example/1\n#EXTINF:-1,Two\nhttp://a.example/1#2\n' +
    '#EXTINF:-1,Three\nHTTP://A.example/1'),
    ['One'])
})

test('a long playlist shows the first 100 and counts them all', () => {
  const text = Array.from({length: 240}, (_, index) => `http://a.example/${index}`).join('\n')
  const {streams, total} = playlistOf(text)
  assert.equal(streams.length, 100)
  assert.equal(total, 240)
})

test('a hostile playlist is read in time', () => {
  const started = performance.now()
  playlistOf(`#EXTINF:-1 ${'a="'.repeat(300000)},x\nhttp://a.example/1`)
  playlistOf(`#EXTINF:${'x-'.repeat(500000)}\nhttp://a.example/1`)
  playlistOf('"'.repeat(PLAYLIST_BYTES * 2))
  assert.ok(performance.now() - started < 3000)
})

test('an address gives a name when it has none', () => {
  assert.equal(nameFromAddress('https://www.harbourfm.example/live'), 'harbourfm.example')
  assert.equal(nameFromAddress('not an address'), '')
})
