import {test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const {formProblem, lockRequest, lockStateText, pinProblem} =
  await import('../web/settings-lock.js')
const {pinRefusal} = await import('../web/pin-ask.js')

test('pinProblem accepts 4 matching digits', () => {
  assert.equal(pinProblem('0428', '0428'), '')
})

test('pinProblem refuses anything but 4 digits', () => {
  for (const pin of ['', '123', '12345', '12a4', ' 123']) {
    assert.equal(pinProblem(pin, pin), 'Type 4 digits.')
  }
})

test('pinProblem refuses PINs that do not match', () => {
  assert.equal(pinProblem('1234', '1243'), 'The PINs do not match.')
})

test('lockStateText says what the lock does in each state', () => {
  assert.match(lockStateText(true), /^On\. Opening Settings on the TV or in the web app needs a 4-digit PIN/)
  assert.match(lockStateText(false), /^Off\./)
  assert.match(lockStateText(true), /type the current PIN\.$/)
})

test('the first PIN needs no current PIN', () => {
  assert.equal(formProblem({mode: 'first', oldPin: '', pin: '4821', again: '4821'}), '')
  assert.deepEqual(lockRequest({mode: 'first', oldPin: '', pin: '4821'}),
    {method: 'PUT', body: {pin: '4821'}})
})

test('a new PIN needs the current PIN', () => {
  assert.equal(formProblem({mode: 'change', oldPin: '', pin: '1357', again: '1357'}),
    'Type the current PIN.')
  assert.equal(formProblem({mode: 'change', oldPin: '4821', pin: '1357', again: '1375'}),
    'The PINs do not match.')
  assert.deepEqual(lockRequest({mode: 'change', oldPin: '4821', pin: '1357'}),
    {method: 'PUT', body: {pin: '1357', old_pin: '4821'}})
})

test('turning the lock off needs the current PIN and no new PIN', () => {
  assert.equal(formProblem({mode: 'off', oldPin: '48', pin: '', again: ''}),
    'Type the current PIN.')
  assert.equal(formProblem({mode: 'off', oldPin: '4821', pin: '', again: ''}), '')
  assert.deepEqual(lockRequest({mode: 'off', oldPin: '4821', pin: ''}),
    {method: 'DELETE', body: {old_pin: '4821'}})
})

test('a refused PIN shows the wait when the box sets one', () => {
  assert.equal(pinRefusal({status: 403, message: 'Wrong PIN.', data: {wait_seconds: 0}}),
    'Wrong PIN.')
  assert.equal(pinRefusal({status: 403, message: 'Wrong PIN.', data: {wait_seconds: 60}}),
    'Too many wrong PINs. Try again in 60 seconds.')
  assert.match(pinRefusal({status: 429, message: 'x', data: {wait_seconds: 300}}),
    /Try again in 5 minutes\.$/)
})
