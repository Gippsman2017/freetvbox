import {test} from 'node:test'
import assert from 'node:assert/strict'
import {clashSizeText, moveChoices, skippedNetworksText} from '../web/format.js'

const clash = {
  tuners: 4,
  networks: [
    {name: 'ABC', shows: 'Vera', skipped: false},
    {name: 'Seven', shows: 'My Kitchen Rules', skipped: true},
    {name: 'Nine', shows: 'The Block', skipped: true},
  ],
}

test('names every skipped network', () => {
  assert.equal(skippedNetworksText(clash), 'Seven and Nine')
})

test('names no network when nothing skipped', () => {
  assert.equal(skippedNetworksText({...clash, networks: [clash.networks[0]]}), '')
})

test('counts networks against tuners', () => {
  assert.equal(clashSizeText(clash), '3 networks, 4 tuners')
})

test('offers only the moves that stay inside the list', () => {
  assert.deepEqual(moveChoices(0, 3), {up: false, down: true})
  assert.deepEqual(moveChoices(1, 3), {up: true, down: true})
  assert.deepEqual(moveChoices(2, 3), {up: true, down: false})
})
