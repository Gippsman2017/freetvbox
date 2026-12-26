import {test} from 'node:test'
import assert from 'node:assert/strict'
import {describeInstalledBox} from '../src/check-command.js'

const host = '192.168.1.50'

test('a box that runs Freetvbox gets a plain message and its status rows', async () => {
  const result = await describeInstalledBox({host,
    readFreetvboxd: async () => ({version: '0.63.4', mac: 'aa:bb', tuners: [1, 2, 3, 4]}),
    readStatus: async () => ({tvheadend: 'running (login needed)'})})
  assert.equal(result.message,
    'This box already runs Freetvbox 0.63.4. check is for a box in Service Mode.')
  assert.deepEqual(result.rows.find(([name]) => name === 'Tuners'), ['Tuners', '4'])
  assert.deepEqual(result.rows.find(([name]) => name === 'TVHeadend'),
    ['TVHeadend', 'running (login needed)'])
})

test('a box without a Freetvbox status page goes on to the normal check', async () => {
  const result = await describeInstalledBox({host, readFreetvboxd: async () => null,
    readStatus: async () => assert.fail('status must not be read')})
  assert.equal(result, null)
})
