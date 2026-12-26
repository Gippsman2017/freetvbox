import {afterEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {api, REQUEST_TIMEOUT_MS, UNREACHABLE} from '../web/dom.js'

const realFetch = globalThis.fetch
afterEach(() => { globalThis.fetch = realFetch })

const fetchThatHangsUntilAborted = (seen) => (url, options) => {
  seen.push(options)
  return new Promise((resolve, reject) => {
    options.signal.addEventListener('abort', () => reject(options.signal.reason))
  })
}

test('api: every request carries a timeout signal of about 10 seconds', async () => {
  const seen = []
  globalThis.fetch = async (url, options) => {
    seen.push(options)
    return new Response('{}', {status: 200})
  }
  await api('POST', 'pair/start')
  assert.equal(REQUEST_TIMEOUT_MS, 10000)
  assert.ok(seen[0].signal instanceof AbortSignal)
  assert.equal(seen[0].signal.aborted, false)
})

test('api: a request that times out rejects with the unreachable message', async () => {
  globalThis.fetch = async () => {
    throw new DOMException('The operation timed out.', 'TimeoutError')
  }
  await assert.rejects(api('POST', 'pair/start'), {message: UNREACHABLE, status: 0})
})

test('api: a hung request settles once its signal aborts', async () => {
  const seen = []
  globalThis.fetch = fetchThatHangsUntilAborted(seen)
  const original = AbortSignal.timeout
  const controller = new AbortController()
  AbortSignal.timeout = () => controller.signal
  try {
    const pending = api('GET', 'status')
    controller.abort(new DOMException('The operation timed out.', 'TimeoutError'))
    await assert.rejects(pending, {message: UNREACHABLE})
  } finally {
    AbortSignal.timeout = original
  }
})

test('api: a failed read does not block the next read of the same path', async () => {
  globalThis.fetch = async () => { throw new TypeError('Load failed') }
  await assert.rejects(api('GET', 'status'), {message: UNREACHABLE})
  globalThis.fetch = async () => new Response('{"ok":true}', {status: 200})
  assert.deepEqual(await api('GET', 'status'), {ok: true})
})

test('api: a body that stalls after the headers rejects with the unreachable message', async () => {
  const original = AbortSignal.timeout
  const controller = new AbortController()
  AbortSignal.timeout = () => controller.signal
  globalThis.fetch = async (url, options) => {
    const body = new ReadableStream({
      start(stream) {
        stream.enqueue(new TextEncoder().encode('{"recordings":['))
        options.signal.addEventListener('abort', () => stream.error(options.signal.reason))
      },
    })
    return new Response(body, {status: 200})
  }
  try {
    const pending = api('GET', 'recordings')
    const timedOut = new DOMException('The operation timed out.', 'TimeoutError')
    setTimeout(() => controller.abort(timedOut), 10)
    await assert.rejects(pending, {message: UNREACHABLE, status: 0})
  } finally {
    AbortSignal.timeout = original
  }
})

test('api: browsers without AbortSignal.timeout still get a timeout signal', async () => {
  const original = AbortSignal.timeout
  const seen = []
  AbortSignal.timeout = undefined
  globalThis.fetch = async (url, options) => {
    seen.push(options)
    return new Response('', {status: 200})
  }
  try {
    assert.deepEqual(await api('POST', 'forget'), {})
    assert.ok(seen[0].signal instanceof AbortSignal)
  } finally {
    AbortSignal.timeout = original
  }
})
