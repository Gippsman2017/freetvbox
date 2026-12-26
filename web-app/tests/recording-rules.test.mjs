import {test} from 'node:test'
import assert from 'node:assert/strict'
import {
  FINISH_LATE_CHOICES, channelsText, choicesWith, joinFacts, keepText, minutesText, paddingSummary,
} from '../web/format.js'

test('padding minutes read as on time, one minute or minutes', () => {
  assert.equal(minutesText(0), 'On time')
  assert.equal(minutesText(1), '1 minute')
  assert.equal(minutesText(10), '10 minutes')
})

test('episodes to keep read as all or the newest count', () => {
  assert.equal(keepText(0), 'All episodes')
  assert.equal(keepText(5), 'Newest 5')
})

test('a value set elsewhere joins the choices in order', () => {
  assert.deepEqual(choicesWith(FINISH_LATE_CHOICES, 10), FINISH_LATE_CHOICES)
  assert.deepEqual(choicesWith([0, 5, 10], 7), [0, 5, 7, 10])
  assert.deepEqual(choicesWith([0, 5, 10], -1), [0, 5, 10])
})

test('extra time sums up as minus early and plus late, or nothing', () => {
  assert.equal(paddingSummary(2, 10), '\u22122 min, +10 min')
  assert.equal(paddingSummary(0, 10), '+10 min')
  assert.equal(paddingSummary(5, 0), '\u22125 min')
  assert.equal(paddingSummary(0, 0), '')
})

test('facts keep each dot with the fact before it', () => {
  assert.equal(joinFacts(['ABC TV', '', 'Today', undefined, '2.1GB']),
    'ABC TV\u00a0· Today\u00a0· 2.1GB')
})

test('the channel choice reads as HD only, SD only or both', () => {
  assert.equal(channelsText('hd'), 'HD only')
  assert.equal(channelsText('sd'), 'SD only')
  assert.equal(channelsText('both'), 'Both')
  assert.equal(channelsText(undefined), 'Both')
})
