import {test} from 'node:test'
import assert from 'node:assert/strict'
import {checkFirstBoot, firstBootStop} from '../src/install.js'

const shellWith = (bootLog) => ({run: async () => ({output: bootLog})})

const freshInstallLog = [
  'STARTED PID=1483 WATCHDOG',
  'STAGE freetvboxd uptime=5.68',
  'STOP: Alpine missing',
  'BOOT_HOOK done uptime=5.70',
].join('\n')

test('a fresh install passes the first boot check before Alpine is built', async () => {
  await checkFirstBoot({shell: shellWith(freshInstallLog), tries: 1, pauseMs: 0})
})

test('any other stop fails the first boot check', async () => {
  const log = `${freshInstallLog}\nSTOP: data folder missing`
  await assert.rejects(checkFirstBoot({shell: shellWith(log), tries: 1, pauseMs: 0}),
    /The boot script stopped: STOP: data folder missing/)
})

test('a boot that never starts freetvboxd fails', async () => {
  await assert.rejects(checkFirstBoot({shell: shellWith('STAGE drivers'), tries: 2, pauseMs: 0}),
    /did not start/)
})

test('firstBootStop ignores only the missing Alpine line', () => {
  assert.equal(firstBootStop(freshInstallLog), undefined)
  assert.equal(firstBootStop('STOP: disk not mounted'), 'STOP: disk not mounted')
})
