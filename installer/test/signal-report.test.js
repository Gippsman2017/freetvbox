import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readSignalReport} from '../src/signal-report.js'
import {redactSecrets} from '../src/redact.js'

const group = (mhz, names, strength, errors) => ({frequency: mhz * 1e6, names, name: names,
  channels: 4, checked: true, checked_seconds_ago: 2, locked: true, strength, errors})
const GROUPS = [group(184.5, 'SBS ONE', 86, 0), group(571.5, '7 Brisbane', 56, 5000),
  group(578.5, 'SBS ONE', 55, 3486)]
const mux = (mhz, onid, tsid, facts) => ({uuid: 'a'.repeat(32), network: 'Freetvbox', onid, tsid,
  iptv_url: `http://127.0.0.1:9990/mux/${mhz * 1e6}`, enabled: true, scan_result: 1, num_svc: 8,
  num_chn: 8, ...facts})
const MUXES = [mux(578.5, 3202, 330, {scan_result: 2}), mux(571.5, 1013, 504),
  mux(184.5, 3202, 330), mux(177.5, 1013, 504, {num_chn: 0})]
const SCAN = {stage: 'done', channels_before: 38, channels_after: 38, weak: []}
const RECORD = {at: 1797849780, by: 'box', frequencies: [{frequency: 177500000, result: 'moved_here',
  quality: {rounds: 3, badRounds: 0, errors: 0, strength: 86}}]}
const LOG = ['FREETVBOXD CHANNEL SCAN FREQUENCY=177500000 LOCKED=1',
  'FREETVBOXD CHANNEL SCAN DROP FREQUENCY=177500000 RC=0']

const boxWith = ({checks = 0, isTunerFree = true} = {}) => {
  const asked = []
  let left = checks
  const answers = [
    ['-X POST', () => ''],
    ['/signal/groups', () => JSON.stringify({checking: asked.some((each) => each.includes('POST')) &&
      left-- > 0, tuner_free: isTunerFree, groups: GROUPS})],
    ['/mpegts/mux/grid', () => JSON.stringify({entries: MUXES})],
    ['/channels/scan', () => JSON.stringify(SCAN)],
    ['channel-scan-last.json', () => JSON.stringify(RECORD)],
    ['grep', () => `${LOG.join('\n')}\n`],
  ]
  const run = async (command) => {
    asked.push(command)
    return {code: 0, output: answers.find(([part]) => command.includes(part))?.[1]() ?? ''}
  }
  return {asked, run}
}

const clock = () => {
  const time = {ms: 0}
  return {time, now: () => time.ms, pause: async (ms) => { time.ms += ms }}
}

const read = (shell, {now, pause} = clock()) => readSignalReport({shell, now, pause})

test('each frequency has its ids, its last scan, its strength and its errors', async () => {
  const {frequencies, lastScan, boxScan, installScan, log} = await read(boxWith())
  assert.deepEqual(frequencies.map(({frequency, onid, tsid, scanned, channels, strength,
    errorsLastHour}) => [frequency / 1e6, onid, tsid, scanned, channels, strength, errorsLastHour]),
  [[177.5, 1013, 504, true, 0, undefined, undefined], [184.5, 3202, 330, true, 8, 86, 0],
    [571.5, 1013, 504, true, 8, 56, 5000], [578.5, 3202, 330, false, 8, 55, 3486]])
  assert.deepEqual(lastScan, SCAN)
  assert.deepEqual([boxScan, installScan], [RECORD, null])
  assert.deepEqual(log, LOG)
})

test('the report holds nothing private, and the masks leave it as it is', async () => {
  const report = await read(boxWith())
  assert.deepEqual(redactSecrets(report), report)
  assert.ok(!JSON.stringify(report).includes('a'.repeat(32)))
})

test('a check that never ends holds the report for 16 seconds at most', async () => {
  const time = clock()
  const {frequencies} = await read(boxWith({checks: 1000}), time)
  assert.equal(time.time.ms, 16000)
  assert.equal(frequencies.length, 4)
})

test('a box that hangs on every command holds the report for 30 seconds at most', async () => {
  const time = clock()
  const shell = boxWith({checks: 1000})
  const slow = {run: async (command, {timeoutMs}) => {
    time.time.ms += timeoutMs
    return shell.run(command)
  }}
  await read(slow, time)
  assert.ok(time.time.ms <= 30000, `${time.time.ms} ms`)
})

test('with no free tuner, no check starts and the readings so far are used', async () => {
  const shell = boxWith({isTunerFree: false})
  const {frequencies} = await read(shell)
  assert.ok(shell.asked.every((command) => !command.includes('POST')))
  assert.equal(frequencies.at(-1).errorsLastHour, 3486)
})

test('a box in Service Mode, or a closed shell, gives an empty list at once', async () => {
  const shell = {run: async () => { throw new Error('closed') }}
  const time = clock()
  assert.deepEqual(await read(shell, time), {frequencies: [], lastScan: null, boxScan: null,
    installScan: null, log: []})
  assert.equal(time.time.ms, 0)
})
