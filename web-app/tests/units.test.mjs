import {test} from 'node:test'
import assert from 'node:assert/strict'
import {durationText, megahertzText, paddingSummary, shortMinutesText, sizeText, tunerText}
  from '../web/format.js'

test('lengths use the form of the TV', () => {
  assert.equal(durationText(30 * 60), '30 min')
  assert.equal(durationText(60 * 60), '1h')
  assert.equal(durationText(115 * 60), '1h 55 min')
  assert.equal(shortMinutesText(5), '5 min')
  assert.equal(paddingSummary(2, 10), '−2 min, +10 min')
})

test('sizes in GB keep one decimal, as on the TV', () => {
  assert.equal(sizeText(3e9), '3.0GB')
  assert.equal(sizeText(2.74e9), '2.7GB')
  assert.equal(sizeText(183.4e9), '183GB')
  assert.equal(sizeText(1e12), '1TB')
  assert.equal(sizeText(2e6), '2MB')
})

test('frequencies have a space and one decimal', () => {
  assert.equal(megahertzText(226.5e6), '226.5 MHz')
  assert.equal(tunerText({state: 'streaming', frequency: 184.5e6}), 'In use · 184.5 MHz')
})
