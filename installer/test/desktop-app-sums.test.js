import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import crypto from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {DESKTOP_APPS, DESKTOP_SUMS_FILE} from '../../tools/desktop-app-sums.mjs'
import {signSums, verifySums} from '../../tools/installer-signing.mjs'

const tool = fileURLToPath(new URL('../../tools/desktop-app-sums.mjs', import.meta.url))
const workflow = fs.readFileSync(new URL('../../.github/workflows/desktop-installer.yml',
  import.meta.url), 'utf8')

const folderWith = (names) => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'desktop-app-sums-'))
  for (const name of names) fs.writeFileSync(path.join(folder, name), `app ${name}\n`)
  return folder
}

const run = (folder, version = '1.0.1') =>
  spawnSync(process.execPath, [tool, folder, version], {encoding: 'utf8'})

test('the list names the apps that the workflow attaches to a release', () => {
  const attached = [...workflow.matchAll(/^\s+builds\/(\S+)/gm)].map(([, name]) => name)
  assert.deepEqual([...DESKTOP_APPS].sort(), attached.sort())
})

test('the list holds the version and the checksum of each app, and shasum accepts it', () => {
  const folder = folderWith(DESKTOP_APPS)
  const {status, stderr} = run(folder)
  assert.equal(status, 0, stderr)
  const sums = fs.readFileSync(path.join(folder, DESKTOP_SUMS_FILE), 'utf8')
  assert.match(sums, /^# Freetvbox 1\.0\.1\n/)
  const listed = sums.trim().split('\n').slice(1).map((line) => line.split('  '))
  assert.deepEqual(listed, DESKTOP_APPS.map((name) =>
    [crypto.createHash('sha256').update(`app ${name}\n`).digest('hex'), name]))
  const check = spawnSync('shasum', ['-a', '256', '-c', DESKTOP_SUMS_FILE], {cwd: folder})
  assert.equal(check.status, 0, String(check.stderr))
})

test('a missing app or a version that is no version writes no list', () => {
  const partial = folderWith(DESKTOP_APPS.slice(1))
  assert.notEqual(run(partial).status, 0)
  assert.match(run(partial).stderr, new RegExp(`${DESKTOP_APPS[0]} is not in`))
  const complete = folderWith(DESKTOP_APPS)
  assert.notEqual(run(complete, 'latest').status, 0)
  for (const folder of [partial, complete]) {
    assert.equal(fs.existsSync(path.join(folder, DESKTOP_SUMS_FILE)), false)
  }
})

test('the installer signature covers the list, and a changed list fails', () => {
  const folder = folderWith(DESKTOP_APPS)
  assert.equal(run(folder).status, 0)
  const {privateKey, publicKey} = crypto.generateKeyPairSync('rsa', {modulusLength: 2048})
  const sums = fs.readFileSync(path.join(folder, DESKTOP_SUMS_FILE))
  const signature = signSums({sums, privateKeyPem: privateKey.export({format: 'pem', type: 'pkcs8'})})
  assert.equal(verifySums({sums, signature, publicKey}), true)
  const changed = Buffer.from(String(sums).replace('1.0.1', '1.0.2'))
  assert.equal(verifySums({sums: changed, signature, publicKey}), false)
})
