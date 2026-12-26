import {test} from 'node:test'
import assert from 'node:assert/strict'
import {KEYBOARD, RETRO_BUTTONS, autoPadMode, buttonsOf, keyboardHints, layoutFor, retroMask,
  tapKeyFor}
  from '../web/gamepad-layouts.js'

const SYSTEMS = ['nes', 'gb', 'gbc', 'gba', 'snes', 'megadrive', 'mastersystem',
  'gamegear', 'ps1', 'atari2600']

test('Every console layout uses RetroPad buttons once each and names itself', () => {
  for (const system of SYSTEMS) {
    const layout = layoutFor(system)
    const ids = buttonsOf(layout).map(({retro}) => retro)
    assert.ok(layout.name, system)
    assert.equal(layout.id, system)
    assert.ok(ids.every((id) => RETRO_BUTTONS.includes(id)), system)
    assert.equal(new Set(ids).size, ids.length, system)
    assert.ok(layout.face.buttons.every(({slot}) => slot), system)
  }
})

test('An unknown or missing console falls back to the unnamed SNES layout', () => {
  for (const system of [undefined, '', 'n64']) {
    const layout = layoutFor(system)
    assert.equal(layout.name, '')
    assert.equal(layout.id, '')
    assert.equal(layout.face.arrangement, 'diamond')
    assert.deepEqual(layout.shoulders.left.map(({retro}) => retro), ['l'])
  }
})

test('PS1 has shapes and four shoulder buttons', () => {
  const layout = layoutFor('ps1')
  assert.deepEqual(layout.face.buttons.map(({shape}) => shape),
    ['triangle', 'square', 'circle', 'cross'])
  assert.deepEqual([...layout.shoulders.left, ...layout.shoulders.right].map(({label}) => label),
    ['L2', 'L1', 'R2', 'R1'])
})

test('The held mask follows the RetroPad bit order', () => {
  assert.equal(retroMask(new Set()), 0)
  assert.equal(retroMask(new Set(['b'])), 1)
  assert.equal(retroMask(new Set(['right', 'a'])), (1 << 7) | (1 << 8))
  assert.equal(retroMask(new Set(['r2'])), 1 << 13)
})

test('Taps use the game keys during a game and the menu keys without one', () => {
  assert.equal(tapKeyFor('b', true), 'green')
  assert.equal(tapKeyFor('b', undefined), 'green')
  assert.equal(tapKeyFor('b', false), 'back')
  assert.equal(tapKeyFor('a', false), 'ok')
  assert.equal(tapKeyFor('l', true), undefined)
})

test('Every keyboard binding reaches a RetroPad button and hints follow the console', () => {
  assert.ok(Object.values(KEYBOARD).every((id) => RETRO_BUTTONS.includes(id)))
  const megaDrive = keyboardHints(layoutFor('megadrive'))
  assert.deepEqual(megaDrive.map(({label, key}) => `${label}=${key}`),
    ['X=Q', 'Y=S', 'Z=W', 'A=A', 'B=Z', 'C=X', 'Mode=Shift', 'Start=Enter'])
})

test('A game starting opens the pad and its end restores the earlier mode', () => {
  const opened = autoPadMode({wasPlaying: false, playing: true, padMode: 'numbers',
    openedFrom: null})
  assert.deepEqual(opened, {padMode: 'gamepad', openedFrom: 'numbers'})
  assert.deepEqual(autoPadMode({wasPlaying: true, playing: false, ...opened}),
    {padMode: 'numbers', openedFrom: null})
})

test('A mode chosen during the game stays when the game ends', () => {
  assert.deepEqual(autoPadMode({wasPlaying: true, playing: false, padMode: 'arrows',
    openedFrom: null}), {padMode: 'arrows', openedFrom: null})
})

test('No game field, or a pad already open, changes nothing', () => {
  assert.deepEqual(autoPadMode({wasPlaying: undefined, playing: undefined, padMode: 'arrows',
    openedFrom: null}), {padMode: 'arrows', openedFrom: null})
  assert.deepEqual(autoPadMode({wasPlaying: false, playing: true, padMode: 'gamepad',
    openedFrom: null}), {padMode: 'gamepad', openedFrom: null})
})
