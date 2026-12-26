import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {copyDiskMessage, copyDiskMessageCommand} from '../src/disk-message.js'
import {finishOnBox} from '../src/install.js'

const PROGRAM_TEXT = 'the freetvboxd program'.repeat(100)
const OLD_TEXT = 'the disk-screen of an earlier install'
const STEP = 'Copy the hard drive message to the box'

const makeBox = ({old, program = PROGRAM_TEXT, fakes = {}} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), `disk-message-${process.pid}-`))
  for (const folder of ['bin', 'data', 'home']) fs.mkdirSync(path.join(root, folder))
  if (program) fs.writeFileSync(path.join(root, 'data/freetvboxd'), program, {mode: 0o755})
  const target = path.join(root, 'home/disk-screen')
  if (old) fs.writeFileSync(target, old, {mode: 0o644})
  for (const [name, script] of Object.entries(fakes)) {
    fs.writeFileSync(path.join(root, 'bin', name), `#!/bin/sh\n${script}\n`, {mode: 0o755})
  }
  const command = copyDiskMessageCommand({program: path.join(root, 'data/freetvboxd'), target})
  return {
    target,
    copy: () => spawnSync('sh', ['-c', command], {encoding: 'utf8',
      env: {...process.env, PATH: `${path.join(root, 'bin')}:${process.env.PATH}`}}).status,
    files: () => fs.readdirSync(path.join(root, 'home')),
    text: () => fs.readFileSync(target, 'utf8'),
    mode: () => fs.statSync(target).mode & 0o777,
  }
}

const freeKb = (kb) => `echo 'Filesystem 1024-blocks Used Available Capacity Mounted on'
echo '/dev/mmcblk0p11 999999 1 ${kb} 1% /root'`

test('the first copy is whole, can run and leaves no other file', () => {
  const box = makeBox()
  assert.equal(box.copy(), 0)
  assert.equal(box.text(), PROGRAM_TEXT)
  assert.equal(box.mode(), 0o755)
  assert.deepEqual(box.files(), ['disk-screen'])
})

test('a repair replaces an older copy, and the same copy is not written again', () => {
  const box = makeBox({old: OLD_TEXT})
  assert.equal(box.copy(), 0)
  assert.equal(box.text(), PROGRAM_TEXT)
  const written = fs.statSync(box.target)
  assert.equal(box.copy(), 0)
  assert.equal(fs.statSync(box.target).ino, written.ino)
})

test('a full copy that can\'t run is replaced by one that can', () => {
  const box = makeBox({old: PROGRAM_TEXT})
  assert.equal(box.copy(), 0)
  assert.equal(box.mode(), 0o755)
})

test('each failure keeps the old copy and leaves no part of a new one', () => {
  const neededKb = Math.floor(PROGRAM_TEXT.length / 512) + 65
  const failures = {
    'too little space': {fakes: {df: freeKb(neededKb - 1)}},
    'no answer about the space': {fakes: {df: 'exit 1'}},
    'a copy that differs': {fakes: {cp: 'echo damaged > "$2"'}},
    'a copy that stops part way': {fakes: {cp: 'echo part > "$2"; exit 1'}},
    'a missing source': {program: null},
  }
  for (const [name, setup] of Object.entries(failures)) {
    const withOld = makeBox({old: OLD_TEXT, ...setup})
    assert.notEqual(withOld.copy(), 0, name)
    assert.equal(withOld.text(), OLD_TEXT, name)
    assert.deepEqual(withOld.files(), ['disk-screen'], name)
    const fresh = makeBox(setup)
    assert.notEqual(fresh.copy(), 0, name)
    assert.deepEqual(fresh.files(), [], name)
  }
  assert.equal(makeBox({fakes: {df: freeKb(neededKb)}}).copy(), 0)
})

const runFinish = async ({run, restart}) => {
  const seen = []
  const warnings = []
  const ui = {step: async (label, action) => (seen.push(label), action()),
    warn: (text) => warnings.push(text)}
  const session = {run: async (command) => (seen.push('copy'), run(command)),
    close: () => seen.push('close')}
  await finishOnBox({ui, session, restart: restart && (async () => seen.push('restart'))})
  return {seen, warnings}
}

test('the message is copied before the last restart, with or without that restart', async () => {
  const run = async () => ({code: 0, output: ''})
  const {seen, warnings} = await runFinish({run, restart: true})
  assert.deepEqual(seen, [STEP, 'copy', 'close',
    'Restart once more to prove everything starts by itself', 'restart'])
  assert.deepEqual(warnings, [])
  assert.deepEqual((await runFinish({run, restart: false})).seen, [STEP, 'copy', 'close'])
})

test('a failed copy gives a warning and the install goes on', async () => {
  const failures = [async () => ({code: 1, output: ''}),
    async () => { throw new Error('The box closed the telnet session.') }]
  for (const run of failures) {
    const {seen, warnings} = await runFinish({run, restart: true})
    assert.equal(seen.at(-1), 'restart')
    assert.equal(warnings.length, 1)
    assert.match(warnings[0], /message for a dead hard drive was not saved/)
  }
})

test('the copy comes after the boot settings are confirmed', () => {
  const source = fs.readFileSync(new URL('../src/install.js', import.meta.url), 'utf8')
  const at = (text) => {
    assert.ok(source.includes(text), text)
    return source.indexOf(text)
  }
  assert.ok(at('await runFirstBoot({') < at('await finishOnBox({'))
  const firstBoot = source.slice(at('const runFirstBoot = async'), at('export const saveReleaseSource'))
  assert.match(firstBoot, /if \(needsCommit && !trial\) await confirm\(\)/)
  assert.match(firstBoot, /if \(needsCommit && trial\) await confirm\(\)\n  return \{address/)
})

test('no installer code turns the boot files switch on', async () => {
  const folder = new URL('../src/', import.meta.url)
  for (const name of fs.readdirSync(folder)) {
    assert.doesNotMatch(fs.readFileSync(new URL(name, folder), 'utf8'), /boot-files\.enabled/, name)
  }
  assert.doesNotMatch(copyDiskMessageCommand(), /boot-files/)
})
