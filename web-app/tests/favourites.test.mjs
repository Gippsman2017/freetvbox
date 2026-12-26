import {beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

globalThis.document = {getElementById: () => null, querySelector: () => null,
  querySelectorAll: () => [], createElement: () => ({content: {}})}

const {toggleFavourite} = await import('../web/favourites.js')

let onBox

beforeEach(() => {
  onBox = ['abc', 'nine']
  globalThis.fetch = async (_, {method, body}) => {
    if (method === 'PUT') onBox = JSON.parse(body).channels
    return new Response(JSON.stringify({channels: onBox.map((uuid) => ({uuid}))}))
  }
})

const tapStar = async (uuid, favourite) => {
  let refreshed = 0
  await toggleFavourite({uuid, favourite, onChange: async () => { refreshed++ }})
  assert.equal(refreshed, 1)
}

test('the star adds and removes a channel', async () => {
  await tapStar('jjj', false)
  assert.deepEqual(onBox, ['abc', 'nine', 'jjj'])
  await tapStar('abc', true)
  assert.deepEqual(onBox, ['nine', 'jjj'])
})

test('Add on an old page keeps a channel that the TV has added since', async () => {
  await tapStar('nine', false)
  assert.deepEqual(onBox, ['abc', 'nine'])
})

test('Remove on an old page leaves out a channel that the TV has removed since', async () => {
  await tapStar('jjj', true)
  assert.deepEqual(onBox, ['abc', 'nine'])
})
