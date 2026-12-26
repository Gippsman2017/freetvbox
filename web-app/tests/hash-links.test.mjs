import {test} from 'node:test'
import assert from 'node:assert/strict'
import {samePageHashOf} from '../web/hash-links.js'

const location = {origin: 'http://box', pathname: '/', search: ''}

const linkTo = (href, attributes = {}) => ({
  href: new URL(href, 'http://box/').href,
  target: attributes.target ?? '',
  getAttribute: (name) => (name === 'href' ? href : null),
  hasAttribute: (name) => name in attributes,
})

const click = (overrides = {}) => ({defaultPrevented: false, button: 0, metaKey: false,
  ctrlKey: false, shiftKey: false, altKey: false, ...overrides})

const hashFor = (link, event = click()) => samePageHashOf({event, link, location})

test('samePageHashOf: a plain tap on a tab link gives its hash', () => {
  assert.equal(hashFor(linkTo('#guide')), '#guide')
})

test('samePageHashOf: a tap outside a link is left to the browser', () => {
  assert.equal(hashFor(null), null)
})

test('samePageHashOf: other pages, new windows and downloads are left to the browser', () => {
  assert.equal(hashFor(linkTo('/api')), null)
  assert.equal(hashFor(linkTo('/api#x')), null)
  assert.equal(hashFor(linkTo('https://github.com/')), null)
  assert.equal(hashFor(linkTo('#guide', {target: '_blank'})), null)
  assert.equal(hashFor(linkTo('#guide', {download: ''})), null)
  assert.equal(hashFor(linkTo('#')), null)
})

test('samePageHashOf: modified, secondary and handled clicks are left to the browser', () => {
  const link = linkTo('#guide')
  assert.equal(hashFor(link, click({metaKey: true})), null)
  assert.equal(hashFor(link, click({ctrlKey: true})), null)
  assert.equal(hashFor(link, click({shiftKey: true})), null)
  assert.equal(hashFor(link, click({button: 1})), null)
  assert.equal(hashFor(link, click({defaultPrevented: true})), null)
})
