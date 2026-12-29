import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {importRecordings, readFetchLibrary} from '../src/fetch-recordings.js'
import {context} from './fetch-fixtures.js'
import {write} from './uninstall-fixtures.js'

test('a refused import puts all files back, so the next try finds the recording again', async () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'refused-import-'))
  const files = {mpg: 'video', mda: '540623765', nav: 'places'}
  for (const [kind, text] of Object.entries(files)) write(root, `tmp/sda1/PVR/record7.${kind}`, text)
  const shell = {run: async (command) => {
    const {status, stdout} = spawnSync('sh', ['-c', command.replaceAll('/tmp/sda1', `${root}/tmp/sda1`)],
      {encoding: 'utf8'})
    return {code: status, output: stdout.trim()}
  }}
  const library = () => readFetchLibrary({shell, sources: {recordings: [{diskId: 1}]}})
  const [recording] = (await library()).recordings
  assert.equal(recording.unmatched, true)
  const client = {call: async (name) => {
    if (name.startsWith('dvr/entry/grid')) return {entries: []}
    throw new Error('refused')
  }}
  const [result] = await importRecordings({shell, client, context: context(),
    plan: [{...recording, fileName: 'It\'s back.ts'}]})
  assert.equal(result.outcome, 'tvheadend-refused')
  for (const [kind, text] of Object.entries(files)) {
    assert.equal(fs.readFileSync(path.join(root, `tmp/sda1/PVR/record7.${kind}`), 'utf8'), text)
  }
  assert.equal((await library()).recordings.length, 1)
})
