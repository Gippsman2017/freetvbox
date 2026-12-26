import {test} from 'node:test'
import assert from 'node:assert/strict'
import {nextAiringText} from '../web/format.js'

const now = new Date(2026, 11, 9, 19, 32)
const at = (day, hour, minute) => new Date(2026, 11, day, hour, minute).getTime() / 1000

test('the next airing names the day and the time', () => {
  assert.equal(nextAiringText(at(12, 20, 30), 12, now), 'Record the next airing, Saturday 8:30pm')
  assert.equal(nextAiringText(at(12, 20, 30), 24, now), 'Record the next airing, Saturday 20:30')
})

test('today, tomorrow and a week ahead cannot be mistaken for each other', () => {
  assert.equal(nextAiringText(at(9, 21, 0), 12, now), 'Record the next airing, today 9:00pm')
  assert.equal(nextAiringText(at(10, 0, 5), 12, now), 'Record the next airing, tomorrow 12:05am')
  assert.equal(nextAiringText(at(16, 19, 0), 12, now), 'Record the next airing, 16 December 7:00pm')
})
