import {test} from 'node:test'
import assert from 'node:assert/strict'
import {finishNotice} from '../src/finish-notice.js'

const title = (args) => finishNotice(args)?.title

test('a run ends with one message: done, stopped, or needs you', () => {
  assert.equal(title({action: 'install', reply: {result: {}}}), 'Freetvbox is ready')
  assert.equal(title({action: 'repair', reply: {error: {message: 'x'}}}), 'The repair stopped')
  assert.equal(title({action: 'update', reply: {result: {}}}), 'Freetvbox is updated')
  assert.equal(title({action: 'bring-in', reply: {error: {message: 'x'}}}), 'Bringing in your recordings stopped')
  assert.equal(title({action: 'uninstall', reply: {result: {outcome: 'fetch'}}}), 'Freetvbox is uninstalled')
  assert.equal(title({action: 'uninstall', reply: {result: {outcome: 'silent'}}}), 'The uninstall needs you')
})

test('a cancelled run gives no message', () => {
  assert.equal(finishNotice({action: 'install', reply: {cancelled: true}}), null)
  assert.equal(finishNotice({action: 'follow', reply: {result: {outcome: 'fetch'}}}), null)
})

test('an erased drive and an empty drive have their own title', () => {
  assert.equal(title({action: 'erase-drive', reply: {result: {freeGb: 1}}}), 'The hard drive is erased and ready')
  assert.equal(title({action: 'drive', reply: {result: {freeGb: 1}}}), 'The hard drive is ready')
})
