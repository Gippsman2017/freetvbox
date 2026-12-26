import {test} from 'node:test'
import assert from 'node:assert/strict'
import {downloadAllowed} from '../web/recording-actions.js'

const replyWith = (status, body) => {
  const asked = []
  globalThis.fetch = async (url) => {
    asked.push(url)
    return new Response(JSON.stringify(body), {status})
  }
  return asked
}

test('a download goes ahead when parental controls do not lock the recording', async () => {
  const asked = replyWith(200, {locked: false})
  assert.equal(await downloadAllowed('abc'), true)
  assert.deepEqual(asked, ['/api/v1/recordings/abc/locked'])
})

test('a download stops when parental controls lock the recording', async () => {
  replyWith(200, {locked: true})
  assert.equal(await downloadAllowed('abc'), false)
})

test('a failed check leaves the decision to the server', async () => {
  replyWith(404, {error: 'Unknown API route'})
  assert.equal(await downloadAllowed('abc'), true)
  replyWith(503, {error: 'Could not check parental controls'})
  assert.equal(await downloadAllowed('abc'), true)
})
