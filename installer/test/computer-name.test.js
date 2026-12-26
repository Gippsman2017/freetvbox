import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {computerName, nameComputerCommand, readInstallerComputer} from '../src/computer-name.js'

test('the name of the computer is plain and has no network ending', () => {
  assert.equal(computerName('Lounge-iMac.local'), 'Lounge-iMac')
  assert.equal(computerName('DESKTOP-EXAMPLE'), 'DESKTOP-EXAMPLE')
  assert.equal(computerName('`rm -rf`;$(x)'), 'rm -rf(x)')
  assert.equal(computerName(''), '')
  assert.equal(computerName('a'.repeat(90)).length, 40)
})

test('the name goes to the box as it is, quotes too', async () => {
  const dataDir = await fs.mkdtemp(path.join(os.tmpdir(), 'computer-name-'))
  execFileSync('sh', ['-c', nameComputerCommand({dataDir, name: 'Sam\'s PC'})])
  assert.equal(await fs.readFile(path.join(dataDir, 'installed-from'), 'utf8'), 'Sam\'s PC\n')
  await fs.rm(dataDir, {recursive: true})
})

test('a box without the name gives none', async () => {
  const shellWith = (output) => ({run: async () => ({code: 0, output})})
  assert.equal(await readInstallerComputer({shell: shellWith('')}), null)
  assert.equal(await readInstallerComputer({shell: shellWith('Lounge-iMac\n')}), 'Lounge-iMac')
})
