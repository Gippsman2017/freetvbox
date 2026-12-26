import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'

const home = await fs.mkdtemp(path.join(os.tmpdir(), 'unfinished-install-'))
process.env.FREETVBOX_HOME = home
const {forgetUnfinishedInstall, noteUnfinishedInstall, unfinishedInstall, UNFINISHED_FILE} =
  await import('../src/unfinished-install.js')
const {knownBoxes, boxDirectory} = await import('../src/state.js')
const MAC = '02:00:00:00:00:40'

test('an unfinished install keeps its answers until it is forgotten', async () => {
  assert.equal(await unfinishedInstall(MAC), null)
  await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {'import-series': false}})
  assert.deepEqual(await unfinishedInstall(MAC),
    {action: 'install', answers: {'import-series': false}, backupFile: null})
  assert.deepEqual(await knownBoxes(), [])
  await forgetUnfinishedInstall(MAC)
  assert.equal(await unfinishedInstall(MAC), null)
})

test('a damaged note or a box without a MAC address means no unfinished install', async () => {
  await noteUnfinishedInstall({mac: MAC, action: 'install'})
  await fs.writeFile(path.join(boxDirectory(MAC), UNFINISHED_FILE), '{"action":"format"}')
  assert.equal(await unfinishedInstall(MAC), null)
  await noteUnfinishedInstall({mac: null, action: 'install'})
  assert.equal(await unfinishedInstall(null), null)
  await fs.rm(home, {recursive: true})
})
