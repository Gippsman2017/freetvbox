import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import net from 'node:net'
import zlib from 'node:zlib'
import {freetvboxdStatus} from '../src/discover.js'
import {createTvHold} from '../src/install-hold.js'
import {fetchText} from '../src/kit-source.js'
import {createClient} from '../src/tvheadend.js'
import {readSignal} from '../src/weak-channels.js'

const GUIDE_EVENTS = 8000

const openReply = (status = 200) => {
  const state = {cancelled: false}
  const body = new ReadableStream({pull: (controller) => controller.enqueue(Buffer.alloc(20000)),
    cancel: () => { state.cancelled = true }})
  return {state, response: new Response(body, {status})}
}

const settle = () => new Promise((resolve) => setTimeout(resolve, 20))

const startServer = async (respond) => {
  const server = net.createServer((socket) => {
    socket.on('error', () => {})
    socket.once('data', (request) => respond({socket, request: request.toString()}))
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {url: `http://127.0.0.1:${server.address().port}`, stop: () => server.close()}
}

const replyAndClose = ({socket, body, size = body.length, encoding = 'gzip'}) => {
  socket.write(`HTTP/1.1 200 OK\r\nContent-Encoding: ${encoding}\r\nContent-Length: ${size}\r\n` +
    'Connection: close\r\n\r\n')
  socket.end(body)
}

const guide = () => ({entries: Array.from({length: GUIDE_EVENTS}, (_, index) =>
  ({uuid: crypto.randomUUID(), title: `Programme ${index}`}))})

test('a whole guide that TVHeadend compresses and then closes on is read with no stray error', async () => {
  const wanted = guide()
  const body = zlib.gzipSync(JSON.stringify(wanted))
  const faults = []
  const keep = (error) => faults.push(error)
  process.on('uncaughtException', keep)
  const {url, stop} = await startServer(({socket}) => replyAndClose({socket, body}))
  try {
    for (let count = 0; count < 5; count++) {
      assert.deepEqual(await createClient({url}).call('epg/events/grid?limit=20000'), wanted)
    }
    await settle()
    assert.deepEqual(faults, [])
  } finally {
    process.off('uncaughtException', keep)
    stop()
  }
})

test('a TVHeadend reply that is cut off, damaged or late is an error of that call', async () => {
  const body = zlib.gzipSync(JSON.stringify(guide()))
  const answers = [({socket}) => replyAndClose({socket, body: body.subarray(0, 30000), size: body.length}),
    ({socket}) => replyAndClose({socket, body: Buffer.from('not gzip')}),
    ({socket}) => socket.destroy()]
  for (const answer of answers) {
    const {url, stop} = await startServer(answer)
    await assert.rejects(createClient({url}).call('serverinfo'))
    stop()
  }
})

test('a status reply that is an error, or comes too late, is not left open', async () => {
  const isOpen = async () => true
  const signals = []
  const refused = async (_url, {signal}) => {
    signals.push(signal)
    return openReply(503).response
  }
  assert.equal(await freetvboxdStatus({host: 'box', isOpen, request: refused}), null)
  const late = (_url, {signal}) => {
    signals.push(signal)
    return new Promise(() => {})
  }
  assert.equal(await freetvboxdStatus({host: 'box', isOpen, request: late, timeoutMs: 10}), null)
  assert.deepEqual(signals.map(({aborted}) => aborted), [true, true])
})

test('the calls that need no body cancel it', async (t) => {
  const beat = openReply()
  t.mock.method(globalThis, 'fetch', async () => beat.response)
  const tvHold = createTvHold({shell: {run: async () => ({code: 0})}})
  tvHold.beatAt('box')
  await settle()
  assert.equal(beat.state.cancelled, true)
  await tvHold.release()

  const missing = openReply(404)
  await assert.rejects(fetchText({url: 'http://kit', fetchImpl: async () => missing.response}), /404/)
  assert.equal(missing.state.cancelled, true)

  const busy = openReply(503)
  await readSignal({shell: {run: async () => { throw new Error('no shell') }}, address: 'box',
    frequency: 536500000, bandwidth: 7, fetchReply: async () => busy.response, pause: async () => {}})
  assert.equal(busy.state.cancelled, true)
})
