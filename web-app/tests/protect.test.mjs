import {test} from 'node:test'
import assert from 'node:assert/strict'
import {protectLabel, protectedToast} from '../web/protect.js'

test('the Protect button names what a press does', () => {
  const name = 'Coastal Kitchen, Episode 3'
  assert.equal(protectLabel({recording: {protected: false}, name}),
    'Protect Coastal Kitchen, Episode 3 from auto-delete')
  assert.equal(protectLabel({recording: {protected: true}, name}),
    'Allow auto-delete of Coastal Kitchen, Episode 3')
})

test('the toast says the new state', () => {
  assert.equal(protectedToast(true), 'Protected from auto-delete')
  assert.equal(protectedToast(false), 'Auto-delete allowed')
})
