import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-cut-'))
const {computerCopies, currentFiles, findKeptSets, keptIdsOnBox, tidyComputerCopies} =
  await import('../src/kept.js')
const {boxDirectory} = await import('../src/state.js')

const MAC = '0c:56:5c:8b:21:d4'
const ID = '20261217100000'
const shellThat = (answer) => ({run: async (command) => answer(command)})
const cut = () => ({code: 255, output: ''})

const saveCopy = () => {
  const folder = path.join(boxDirectory(MAC), 'kept', ID)
  fs.mkdirSync(folder, {recursive: true})
  fs.writeFileSync(path.join(folder, 'settings.txt'), 'x')
}

test('a cut list of kept sets never deletes the settings copy on the computer', async () => {
  for (const shell of [
    shellThat((command) => command.includes('ls -1') ? cut() : {code: 0, output: `${MAC}\nINSTALLED`}),
    shellThat(() => ({code: 255, output: `${MAC}\nINSTALLED`})),
  ]) {
    saveCopy()
    await tidyComputerCopies({shell}).catch(() => {})
    assert.deepEqual(await computerCopies(MAC), [ID])
  }
})

test('a complete list with no kept set still deletes an old settings copy', async () => {
  saveCopy()
  await tidyComputerCopies({shell: shellThat((command) => command.includes('ls -1')
    ? {code: 0, output: ''} : {code: 0, output: `${MAC}\nINSTALLED`})})
  assert.deepEqual(await computerCopies(MAC), [])
})

test('a dropped connection is not an empty box', async () => {
  const shell = shellThat(cut)
  await assert.rejects(keptIdsOnBox({shell}), /could not be read/)
  await assert.rejects(findKeptSets({shell, mac: MAC}), /connection to the box dropped/)
  await assert.rejects(currentFiles({shell}), /connection to the box dropped/)
  assert.equal((await currentFiles({shell: shellThat(() => ({code: 1, output: ''}))}))['settings.conf'], '')
})
