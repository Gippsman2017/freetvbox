import {test} from 'node:test'
import assert from 'node:assert/strict'
import {awayDetails, awayFact} from '../web/away.js'

test('awayDetails: an older box with no tailnet status shows no card', () => {
  assert.equal(awayDetails(undefined), null)
  assert.equal(awayFact(undefined), null)
})

test('awayDetails: off says where to turn it on', () => {
  const details = awayDetails({state: 'off'})
  assert.deepEqual(details.rows, [])
  assert.match(details.detail, /^Off\. /)
  assert.match(details.detail, /turn on Away from home on the TV \(Settings, then Network\)/)
  assert.equal(awayFact({state: 'off'}), 'Off')
})

test('awayDetails: on shows the address from the Tailscale name and the account', () => {
  const tailnet = {state: 'on', name: 'freetvbox-1', account: 'you@example.com',
    address: '100.101.102.103'}
  const details = awayDetails(tailnet)
  assert.deepEqual(details.rows, [['State', 'On'], ['Address', 'http://freetvbox-1'],
    ['Tailscale account', 'you@example.com']])
  assert.match(details.detail, /open `http:\/\/freetvbox-1` in a browser/)
  assert.match(details.detail, /Pair each device at this address once while you are at home/)
  assert.equal(awayFact(tailnet), 'http://freetvbox-1')
})

test('awayDetails: on without a name falls back to freetvbox and skips a missing account', () => {
  assert.deepEqual(awayDetails({state: 'on'}).rows,
    [['State', 'On'], ['Address', 'http://freetvbox']])
})

test('awayDetails: unfinished states point back to the TV', () => {
  assert.deepEqual(awayDetails({state: 'setting-up', percent: 45}).rows,
    [['State', 'Setting up (45%)']])
  assert.deepEqual(awayDetails({state: 'sign-in'}).rows,
    [['State', 'Waiting for sign-in on the TV']])
  assert.deepEqual(awayDetails({state: 'setup-failed'}).rows, [['State', 'Not set up']])
  assert.match(awayDetails({state: 'starting'}).detail, /^Finish on the TV: Settings, then Network/)
})
