import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import crypto from 'node:crypto'
import {spawnSync} from 'node:child_process'
import {showBootSplash, splashResultIn, splashShown, SPLASH_RESULTS} from '../src/boot-splash.js'
import {splashImage, corruptHeader} from './uninstall-fixtures.js'

const PIXEL_START = 256 * 512
const PIXEL_BYTES = 829440

test('the Fetch picture in config0 is replaced and the header and config1 stay as they were', async () => {
  const box = makeSplashBox()
  const headerBefore = header(box.p3)
  const originalBefore = md5(fs.readFileSync(box.p4))
  assert.equal(await box.show(), SPLASH_RESULTS.written)
  assert.equal(pixels(box.p3), md5(fs.readFileSync(box.image)))
  assert.equal(header(box.p3), headerBefore)
  assert.equal(md5(fs.readFileSync(box.p4)), originalBefore)
  assert.equal(splashShown(SPLASH_RESULTS.written), true)
})

test('a second run finds the Freetvbox picture and writes nothing', async () => {
  const box = makeSplashBox()
  await box.show()
  const written = fs.statSync(box.p3).mtimeMs
  assert.equal(await box.show(), SPLASH_RESULTS.already)
  assert.equal(fs.statSync(box.p3).mtimeMs, written)
})

test('an unknown picture in config0 is left alone', async () => {
  const box = makeSplashBox({p3Fill: 0x33})
  const before = md5(fs.readFileSync(box.p3))
  assert.equal(await box.show(), SPLASH_RESULTS.unknown)
  assert.equal(md5(fs.readFileSync(box.p3)), before)
})

test('a header that does not match the known layout stops the write', async () => {
  const box = makeSplashBox()
  corruptHeader(box.p4)
  const before = md5(fs.readFileSync(box.p3))
  assert.equal(await box.show(), SPLASH_RESULTS.badHeader)
  assert.equal(md5(fs.readFileSync(box.p3)), before)
})

test('an image of the wrong size stops the write', async () => {
  const box = makeSplashBox({imageBytes: PIXEL_BYTES - 512})
  const before = md5(fs.readFileSync(box.p3))
  assert.equal(await box.show(), SPLASH_RESULTS.badImage)
  assert.equal(md5(fs.readFileSync(box.p3)), before)
})

test('a write that does not verify reports the put-back and keeps the Fetch picture', async () => {
  const box = makeSplashBox()
  fs.chmodSync(box.p3, 0o444)
  const before = md5(fs.readFileSync(box.p3))
  assert.equal(await box.show(), SPLASH_RESULTS.putBack)
  assert.equal(md5(fs.readFileSync(box.p3)), before)
  assert.equal(splashShown(SPLASH_RESULTS.putBack), false)
})

test('results are read only from whole output lines, never from the echoed script', () => {
  assert.equal(splashResultIn('  { echo SPLASH_WRITTEN; return; }\nSPLASH_ALREADY\n'),
    SPLASH_RESULTS.already)
  assert.equal(splashResultIn('echo SPLASH_WRITTEN'), null)
})

const makeSplashBox = ({p3Fill = 0x22, imageBytes = PIXEL_BYTES} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'boot-splash-'))
  const tools = path.join(root, 'tools')
  fs.mkdirSync(tools)
  if (!hasCommand('md5sum')) {
    writeTool(tools, 'md5sum',
      'if [ $# -eq 0 ]; then echo "$(md5 -q)  -"; else for f; do echo "$(md5 -q "$f")  $f"; done; fi')
  }
  writeTool(tools, 'sync', 'exit 0')
  const p3 = path.join(root, 'splash-p3')
  const p4 = path.join(root, 'splash-p4')
  fs.writeFileSync(p3, splashImage(p3Fill))
  fs.writeFileSync(p4, splashImage(0x22))
  const image = path.join(root, 'boot-splash.raw')
  fs.writeFileSync(image, crypto.randomBytes(imageBytes))
  const environment = {...process.env, PATH: `${tools}:${process.env.PATH}`}
  const shell = {
    upload: async ({data, path: file}) => fs.writeFileSync(file, data),
    run: async (command) => {
      const result = spawnSync('sh', ['-c', command], {encoding: 'utf8', env: environment})
      return {code: result.status, output: `${result.stdout}${result.stderr}`}
    },
  }
  return {p3, p4, image, show: () => showBootSplash({shell, image, target: p3, original: p4})}
}

const pixels = (file) => md5(fs.readFileSync(file).subarray(PIXEL_START, PIXEL_START + PIXEL_BYTES))
const header = (file) => md5(fs.readFileSync(file).subarray(0, PIXEL_START))
const md5 = (data) => crypto.createHash('md5').update(data).digest('hex')

const hasCommand = (name) => spawnSync('sh', ['-c', `command -v ${name}`]).status === 0

const writeTool = (tools, name, body) => {
  const file = path.join(tools, name)
  fs.writeFileSync(file, `#!/bin/sh\n${body}\n`)
  fs.chmodSync(file, 0o755)
}
