import {mock, test} from 'node:test'
import assert from 'node:assert/strict'
import {BLANK_PIN_ENTRY, PAIRING_MIN_MS, SETTINGS_PIN_MIN_MS, canRetryPin, pairedHold, pinAnswer,
  pinAfterFailure, pinAfterTyping, pinChecking, pinDigits, shouldCheckPin} from '../web/pin-entry.js'

const settle = () => new Promise((resolve) => setImmediate(resolve))

const withFakeClock = (run) => async () => {
  mock.timers.enable({apis: ['setTimeout']})
  const pass = async (ms) => {
    await settle()
    mock.timers.tick(ms)
    await settle()
  }
  try {
    await run(pass)
  } finally {
    mock.timers.reset()
  }
}

const watch = (promise) => {
  const watched = {state: 'pending'}
  promise.then(() => { watched.state = 'done' }, () => { watched.state = 'failed' })
  return watched
}

test('an instant pairing shows as pairing for 2 seconds', withFakeClock(async (pass) => {
  const answer = watch(pinAnswer({minimumMs: PAIRING_MIN_MS, request: Promise.resolve()}))
  await pass(1999)
  assert.equal(answer.state, 'pending')
  await pass(1)
  assert.equal(answer.state, 'done')
}))

test('a wrong code shows after the same 2 seconds', withFakeClock(async (pass) => {
  const request = Promise.reject(new Error('Wrong code'))
  const answer = watch(pinAnswer({minimumMs: PAIRING_MIN_MS, request}))
  await pass(1999)
  assert.equal(answer.state, 'pending')
  await pass(1)
  assert.equal(answer.state, 'failed')
}))

test('a Settings PIN has the same wait for 1 second', withFakeClock(async (pass) => {
  const answer = watch(pinAnswer({minimumMs: SETTINGS_PIN_MIN_MS, request: Promise.resolve()}))
  await pass(999)
  assert.equal(answer.state, 'pending')
  await pass(1)
  assert.equal(answer.state, 'done')
}))

test('a slow answer adds no wait after it arrives', withFakeClock(async (pass) => {
  const {promise, resolve} = Promise.withResolvers()
  const answer = watch(pinAnswer({minimumMs: PAIRING_MIN_MS, request: promise}))
  await pass(6000)
  assert.equal(answer.state, 'pending')
  resolve()
  await settle()
  assert.equal(answer.state, 'done')
}))

test('the 2 seconds start when the intro ends', withFakeClock(async (pass) => {
  const intro = Promise.withResolvers()
  const answer = watch(pinAnswer({minimumMs: PAIRING_MIN_MS, request: Promise.resolve(),
    introDone: intro.promise}))
  await pass(5000)
  assert.equal(answer.state, 'pending')
  intro.resolve()
  await pass(1999)
  assert.equal(answer.state, 'pending')
  await pass(1)
  assert.equal(answer.state, 'done')
}))

test('Paired stays for 1.5 seconds after the half second that draws the tick',
  withFakeClock(async (pass) => {
    const hold = watch(pairedHold())
    await pass(1999)
    assert.equal(hold.state, 'pending')
    await pass(1)
    assert.equal(hold.state, 'done')
  }))

const typed = (...texts) => texts.reduce(pinAfterTyping, BLANK_PIN_ENTRY)

test('the sixth digit starts the check', () => {
  assert.equal(shouldCheckPin(typed('12345')), false)
  assert.equal(shouldCheckPin(typed('123456')), true)
})

test('a pasted code with spaces or dashes keeps all six digits', () => {
  assert.equal(pinDigits('123 456'), '123456')
  assert.equal(pinDigits('12-34-56'), '123456')
  assert.equal(shouldCheckPin(typed('123 456')), true)
})

test('extra digits are cut to six', () => {
  assert.equal(typed('1234567').digits, '123456')
})

test('no second check runs while one is in flight', () => {
  assert.equal(shouldCheckPin(pinChecking('123456')), false)
})

test('a refused code empties the field for the next code', () => {
  for (const status of [401, 409, 429]) {
    const refused = pinAfterFailure(pinChecking('123456'), status)
    assert.deepEqual(refused, {digits: '', failed: true, checking: false})
    assert.equal(canRetryPin(status), false)
    assert.equal(shouldCheckPin(pinAfterTyping(refused, '654321')), true)
  }
})

test('a network or server failure keeps the code to send again', () => {
  for (const status of [0, 502, 503]) {
    const failed = pinAfterFailure(pinChecking('123456'), status)
    assert.deepEqual(failed, {digits: '123456', failed: true, checking: false})
    assert.equal(shouldCheckPin(failed), true)
    assert.equal(canRetryPin(status), true)
  }
})

test('typing after a failure clears its mark', () => {
  const failed = pinAfterFailure(pinChecking('123456'), 401)
  assert.equal(pinAfterTyping(failed, '1').failed, false)
})
