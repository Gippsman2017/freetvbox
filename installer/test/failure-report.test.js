import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {makeFailureReport, saveFailureReport} from '../src/failure-report.js'

const LIBRARY = '/home/hybroad/lib/libzebra.so'
const MD5 = '0123456789abcdef0123456789abcdef'
const fingerprint = {identity: {model: 'M616T', factoryVersion: '1.0.1900'},
  files: {[LIBRARY]: MD5},
  libraryCheck: {ran: true, mismatch: null, places: {window: {state: 'unsure', at: 236}}}}
const LOG = ['FREETVBOXD TUNER_WORDS TAG=1 1 0 0', 'link 02:00:5e:10:20:30 password=hunter2',
  'SERIAL=XY998877 seen from 203.0.113.9',
  'FREETVBOXD GUIDE SERIES TITLE=Harbour Kids CHANNEL=Example RULE=x FOUND=1',
  'FREETVBOXD PLAYER RECORDING URL=file:///recordings/Harbour-Kids.ts RC=0',
  'FREETVBOXD VOICE HEARD="play harbour" INTENT=1 QUERY="harbour"',
  '[/input.c:684]Message:+++10ef4664', 'HOSTNAME freetvbox-2030',
  '!!! Assert at nexus/modules/transport/src/nexus_parser_band.c:186'].join('\n')
const BOOT = 'STAGE network uptime=3\nFALLBACK 169.254.32.48 added\nTELNET limited to 169.254.32.48'

const shell = {run: async (command) => {
  if (command.startsWith('md5sum')) throw new Error('Timed out')
  return {code: 0, output: command.includes('boot.log') ? BOOT
    : command.startsWith('tail') ? LOG : 'line'}
}}

test('a report holds the versions, the places, the failed part and the last lines', async () => {
  const report = await makeFailureReport({shell, fingerprint, failedPart: 'live TV',
    reason: 'no sound', parts: [{part: 'live TV', result: 'failed'}]})
  assert.equal(report.failedPart, 'live TV')
  assert.equal(report.identity.factoryVersion, '1.0.1900')
  assert.equal(report.files[LIBRARY], MD5)
  assert.equal(report.libraryCheck.places.window.state, 'unsure')
  assert.deepEqual(report.box.lastLines, ['FREETVBOXD TUNER_WORDS TAG=1 1 0 0', 'FREETVBOXD GUIDE …',
    'FREETVBOXD PLAYER …', 'FREETVBOXD VOICE …',
    '!!! Assert at nexus/modules/transport/src/nexus_parser_band.c:186'])
  assert.deepEqual(report.box.bootLog, ['STAGE network uptime=3', 'TELNET limited to ********'])
  assert.deepEqual(report.box.libraries, ['Not read: Timed out'])
})

test('a report holds no password, serial number, MAC or public address', async () => {
  const text = JSON.stringify(await makeFailureReport({shell, fingerprint, reason: 'x'}))
  for (const secret of ['hunter2', 'XY998877', '5e:10', '2030', '203.0.113.9', 'arbour',
    '4664', '32.48']) {
    assert.ok(!text.includes(secret), secret)
  }
})

test('a box that is gone still gives a report', async () => {
  const report = await makeFailureReport({shell: null, fingerprint, reason: 'gone'})
  assert.match(report.box, /could not be reached/)
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-report-'))
  const file = await saveFailureReport({report, directory})
  assert.match(path.basename(file), /^freetvbox-report-1\.0\.1900-\d{14}\.json$/)
  assert.equal(JSON.parse(await fs.readFile(file, 'utf8')).reason, 'gone')
  await fs.rm(directory, {recursive: true})
})
