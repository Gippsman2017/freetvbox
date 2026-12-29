import {test, after} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

const home = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-ssh-stop-'))
process.env.FREETVBOX_HOME = home
const {confirmWithHelp} = await import('../src/install.js')
const {installedMemconfig} = await import('../src/memconfig.js')
const {boxDirectory} = await import('../src/state.js')
const {ensureSshKey} = await import('../src/ssh-key.js')

after(() => fs.rmSync(home, {recursive: true, force: true}))

const MAC = '02:00:00:00:00:77'
const ORIGINAL = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const PASSED = ['live TV', 'playback of the test recording'].map((part) => ({part, result: 'passed'}))
const STATE = 'LISTENS freetvbox dropbear\nBANNER SSH-2.0-dropbear_2025.88\nHOST_SHELL works'

const pretendBox = () => {
  const box = {memconfig: ORIGINAL, isPending: true, hasFiles: true, isRestarted: false, commands: []}
  const answer = (command) => {
    if (command.startsWith('strings /dev/mmcblk0p')) return `MEMCONFIG=${box.memconfig}`
    const written = /-env MEMCONFIG '([^']*)'|MEMCONFIG '([^']*)'/.exec(command)
    if (written) {
      box.memconfig = written[1] ?? written[2]
      return 'congratulation, ok'
    }
    if (command.includes('STILL_RUNNING')) return 'STILL_RUNNING'
    if (/ssh-(state|repair)/.test(command)) return STATE
    if (command.includes('TRIAL_FILES_REMOVED')) {
      box.hasFiles = false
      return 'TRIAL_FILES_REMOVED'
    }
    if (command.startsWith('rm -f') && command.includes('/pending')) box.isPending = false
    if (command.includes('reboot')) box.isRestarted = true
    return ''
  }
  const shell = {close: () => {}, upload: async () => {}, run: async (command) => {
    box.commands.push(command)
    return {code: 0, output: answer(command)}
  }}
  return {box, shell}
}

const stopAt = async ({answers, opens = [false, false, false, false], facts = {}, parts = PASSED}) => {
  const {box, shell} = pretendBox()
  const tv = []
  const notes = []
  const ui = {step: async (_label, work) => work(), info: () => {}, warn: () => {}, note: (text) => notes.push(text),
    chooseAfterStop: async () => answers.shift(), confirm: async () => true}
  const tvHold = {release: async () => tv.push('free'), hold: async () => tv.push('held'), beatAt: () => {},
    useShell: () => {}}
  const openSsh = async () => {
    if (opens.shift() ?? true) return {close: () => {}}
    throw Object.assign(new Error('SSH failed.'), {cause: Object.assign(new Error('refused'), {code: 'ECONNREFUSED'})})
  }
  const keyFile = await ensureSshKey({mac: MAC})
  const error = await confirmWithHelp({ui, address: '192.0.2.1', trial: true, trialRun: {session: shell, parts},
    tvHold, secrets: {keyFile}, check: {openSsh, pauseMs: 1},
    facts: {mac: MAC, original: ORIGINAL, environment: {MEMCONFIG: ORIGINAL}, ...facts},
    assessment: {fingerprint: {identity: {factoryVersion: '1.0.1296'}, files: {}}}})
    .then(() => null, (reason) => reason)
  return {box, error, tv, notes}
}

const savedTrial = () => JSON.parse(fs.readFileSync(path.join(boxDirectory(MAC), 'fingerprint.json'))).trialBoot

test('an install whose TV worked stays on the box, unconfirmed, when only SSH fails', async () => {
  const {box, error, tv, notes} = await stopAt({answers: ['leave']})
  assert.deepEqual([box.hasFiles, box.isPending, box.isRestarted, box.memconfig], [true, true, false, ORIGINAL])
  assert.deepEqual(tv, ['free'])
  assert.match(error.message, /TV and recording worked\./)
  assert.doesNotMatch(`${error.message} ${error.advice}`, /1296|version/)
  assert.equal(savedTrial().result, 'stopped')
  assert.ok(notes.includes('LISTENS freetvbox dropbear'))
  const [report] = fs.readdirSync(path.join(home, 'reports'))
  const saved = JSON.parse(fs.readFileSync(path.join(home, 'reports', report)))
  assert.equal(saved.failedPart, 'SSH')
  assert.match(saved.reason, /^blocked: /)
  assert.ok(saved.ssh.includes('HOST_SHELL works'))
})

test('Try again confirms the boot settings and deletes nothing', async () => {
  const {box, error, tv} = await stopAt({answers: ['again']})
  assert.equal(error, null)
  assert.deepEqual([box.hasFiles, box.isPending, box.isRestarted], [true, false, false])
  assert.equal(box.memconfig, installedMemconfig({original: ORIGINAL}))
  assert.deepEqual(tv, ['free', 'held'])
})

test('a repair that works needs no question', async () => {
  const {box, error} = await stopAt({answers: [], opens: [false, false, true]})
  assert.equal(error, null)
  assert.equal(box.isPending, false)
})

test('Remove deletes only the files of this install and restarts the box in Service Mode', async () => {
  const fresh = await stopAt({answers: ['remove']})
  assert.equal(fresh.error.code, 'freetvbox-removed')
  assert.deepEqual([fresh.box.hasFiles, fresh.box.isRestarted, fresh.box.memconfig], [false, true, ORIGINAL])
  const older = await stopAt({answers: ['remove'], facts: {dataExisted: true}})
  assert.deepEqual([older.box.hasFiles, older.box.isRestarted], [true, true])
  assert.match(older.error.advice, /stay on the hard drive/)
})

test('a TV part that was not sure is not called working', async () => {
  const {error} = await stopAt({answers: [null], parts: [{part: 'live TV', result: 'unsure'}]})
  assert.doesNotMatch(error.message, /worked/)
})
