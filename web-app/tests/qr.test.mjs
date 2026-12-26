import {test} from 'node:test'
import assert from 'node:assert/strict'
import {createHash} from 'node:crypto'
import {qrModules} from '../web/qr.js'

const fingerprint = (modules) => createHash('sha256')
  .update(modules.map((row) => row.map((dark) => (dark ? '1' : '0')).join('')).join('\n'))
  .digest('hex').slice(0, 16)

const MATCH_LVGL_QRCODEGEN = [
  ['http://freetvbox-1a2b/#pair=482913', 29, '3f49ca7a06e9468f'],
  ['http://192.168.1.20/#pair=000000', 29, '55160240ca489c33'],
  ['http://freetvbox.lan:8080/#pair=482913', 29, 'b46bb87cc645d571'],
  ['http://[fd7a:115c:a1e0::1]/#pair=482913', 29, '7abd765cbb316d16'],
  [`http://${'b'.repeat(60)}.example/#pair=000000`, 41, 'ec20c120bfa5d390'],
  [`http://${'c'.repeat(100)}.lan/#pair=482913`, 49, '27b17ac9e16ed8b2'],
  [`http://${'d'.repeat(63)}.${'e'.repeat(63)}/#pair=999999`, 49, 'fdc5bf114102ac9f'],
]

test('qrModules matches the lvgl qrcodegen output for these links', () => {
  for (const [link, size, expected] of MATCH_LVGL_QRCODEGEN) {
    const modules = qrModules(link)
    assert.equal(modules.length, size, link)
    assert.ok(modules.every((row) => row.length === size), link)
    assert.equal(fingerprint(modules), expected, link)
  }
})

test('qrModules draws the three finder squares', () => {
  const modules = qrModules('http://freetvbox-1a2b/#pair=482913')
  const size = modules.length
  for (const [x, y] of [[0, 0], [size - 7, 0], [0, size - 7]]) {
    assert.equal(modules[y][x], true)
    assert.equal(modules[y + 1][x + 1], false)
    assert.equal(modules[y + 3][x + 3], true)
  }
})

test('qrModules refuses text longer than a version 10 code holds', () => {
  assert.equal(qrModules('x'.repeat(213)).length, 57)
  assert.throws(() => qrModules('x'.repeat(214)), /too long/)
})
