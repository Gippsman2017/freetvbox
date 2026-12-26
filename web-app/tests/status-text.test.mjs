import {test} from 'node:test'
import assert from 'node:assert/strict'
import {signalRow} from '../web/status-text.js'

const group = {frequency: 557.5e6, names: 'C44', checked: true, locked: true, weak: true,
  strength: 22, checked_seconds_ago: 10}

test('a weak signal with no errors is weak and has no errors to mark', () => {
  const row = signalRow({...group, errors: 0}, 12)
  assert.equal(row.weak, true)
  assert.equal(row.hasErrors, false)
  assert.equal(row.errors, 'No errors')
})

test('a weak signal with errors marks the errors', () => {
  const row = signalRow({...group, errors: 212}, 12)
  assert.equal(row.hasErrors, true)
  assert.equal(row.errors, '212 errors in the last hour')
})
