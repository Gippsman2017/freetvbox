import {test} from 'node:test'
import assert from 'node:assert/strict'
import {exactParts} from '../web/exact-text.js'

test('words in backticks get the box and the rest stays plain', () => {
  assert.deepEqual(exactParts('Open `http://freetvbox` in a browser.'), [
    {words: 'Open ', exact: false},
    {words: 'http://freetvbox', exact: true},
    {words: ' in a browser.', exact: false},
  ])
})

test('a sentence with no backticks is one plain part, and no text has no parts', () => {
  assert.deepEqual(exactParts('Off.'), [{words: 'Off.', exact: false}])
  assert.deepEqual(exactParts(''), [])
})
