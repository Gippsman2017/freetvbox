import {test} from 'node:test'
import assert from 'node:assert/strict'
import {addressOf, expiryText} from '../web/invite.js'

test('expiryText counts down in minutes and seconds', () => {
  assert.equal(expiryText(120), 'This code expires in 2:00.')
  assert.equal(expiryText(65), 'This code expires in 1:05.')
  assert.equal(expiryText(9), 'This code expires in 0:09.')
})

test('expiryText says how to get a new code once the time is up', () => {
  assert.match(expiryText(0), /^This code expired\. Choose Done, then Pair another device/)
})

test('addressOf shows the link without the code', () => {
  assert.equal(addressOf('http://freetvbox-1a2b/#pair=123456'), 'http://freetvbox-1a2b')
  assert.equal(addressOf('http://freetvbox.lan:8080/#pair=123456'), 'http://freetvbox.lan:8080')
})
