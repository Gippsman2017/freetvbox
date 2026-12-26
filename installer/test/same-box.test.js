import {test} from 'node:test'
import assert from 'node:assert/strict'
import {install} from '../src/install.js'
import {importFromFetch} from '../src/manage.js'

const EXPECTED = '0c:56:5c:00:00:01'
const OTHER = '0c:56:5c:00:00:02'
const ui = {step: async (label, action) => action(), confirm: async () => assert.fail('it asked')}

const otherBox = () => {
  const seen = {commands: [], closed: 0}
  const output = [OTHER, '', '', '', '', '', 'installed', '', '', ''].join('@@')
  return {seen, shell: {upload: async () => assert.fail('it copied a file'),
    close: () => { seen.closed += 1 },
    run: async (command) => {
      seen.commands.push(command)
      return {code: 0, output}
    }}}
}

test('an import never starts on another box', async () => {
  const {seen, shell} = otherBox()
  await assert.rejects(importFromFetch({host: 'box', mac: EXPECTED, ui, connect: async () => shell}),
    /Another box has this address now/)
  assert.deepEqual([seen.commands.length, seen.closed], [1, 1])
})

test('an install never starts on another box', async () => {
  const {seen, shell} = otherBox()
  await assert.rejects(install({host: 'box', mac: EXPECTED, ui, connect: async () => shell,
    readPayload: async () => ({}), look: async () => ({mac: OTHER})}), /Another box has this address now/)
  assert.deepEqual([seen.commands.length, seen.closed], [0, 1])
})
