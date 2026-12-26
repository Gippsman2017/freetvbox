import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync, spawnSync} from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import {ensureSshKey} from '../src/ssh-key.js'
import {temporaryFolder} from './ssh-server-fixture.js'

const inFolder = async (work) => {
  const folder = temporaryFolder()
  try {
    await work(folder)
  } finally {
    fs.chmodSync(folder, 0o700)
    fs.rmSync(folder, {recursive: true})
  }
}
const mac = '0c:56:5c:00:00:01'

test('a key pair is made once, private to the user, with the box name in the public half',
  () => inFolder(async (folder) => {
    const directory = path.join(folder, 'a folder é')
    const keyFile = await ensureSshKey({mac, directory})
    const made = fs.readFileSync(keyFile, 'utf8')
    assert.equal(fs.statSync(keyFile).mode & 0o777, 0o600)
    assert.match(fs.readFileSync(`${keyFile}.pub`, 'utf8'),
      /^ssh-ed25519 \S+ freetvbox-0c:56:5c:00:00:01\n$/)
    await ensureSshKey({mac, directory})
    assert.equal(fs.readFileSync(keyFile, 'utf8'), made)
    assert.deepEqual(fs.readdirSync(directory).sort(), ['id_ed25519', 'id_ed25519.pub'])
  }))

test('OpenSSH reads the key', {skip: spawnSync('ssh-keygen', ['-?']).error && 'no ssh-keygen'},
  () => inFolder(async (folder) => {
    const keyFile = await ensureSshKey({mac, directory: folder})
    const derived = execFileSync('ssh-keygen', ['-y', '-f', keyFile], {encoding: 'utf8'})
    assert.equal(derived.split(' ')[1].trim(),
      fs.readFileSync(`${keyFile}.pub`, 'utf8').split(' ')[1])
  }))

test('a folder that cannot be written gives the reason and the folder',
  {skip: process.getuid?.() === 0 && 'root writes everywhere'}, () => inFolder(async (folder) => {
    fs.chmodSync(folder, 0o500)
    await assert.rejects(ensureSshKey({mac, directory: path.join(folder, 'box')}),
      {message: /could not save its SSH key \(EACCES\)/, advice: /disk is not full/})
  }))
