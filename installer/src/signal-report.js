import {DATA_DIR} from './box.js'
import {SCAN_RECORD_FILE} from './channel-copies.js'
import {muxFrequency} from './weak-channels.js'

const CURL = `/sbin/chroot ${DATA_DIR}/alpine /usr/bin/curl -s --max-time 4`
const ON_BOX = 'http://127.0.0.1:9990'
const GROUPS_COMMAND = `${CURL} ${ON_BOX}/signal/groups`
const CHECK_COMMAND = `${CURL} -X POST ${ON_BOX}/status/check`
const SCAN_COMMAND = `${CURL} ${ON_BOX}/channels/scan`
const MUXES_COMMAND = `${CURL} 'http://127.0.0.1:9981/api/mpegts/mux/grid?limit=200'`
const LAST_SCAN_FILE = `${DATA_DIR}/channel-scan-last.json`
const LOG_COMMAND = 'for name in freetvboxd.older.log freetvboxd.previous.log freetvboxd.log; do ' +
  `grep -aE 'FREETVBOXD (CHANNEL SCAN|SIGNAL_CHECK) ' ${DATA_DIR}/$name 2>/dev/null; done | tail -120`
const COMMAND_MS = 5000
const CHECK_MS = 16000
const REPORT_MS = 25000
const POLL_MS = 2000

export const readSignalReport = async ({shell: box, pause = sleep, now = Date.now}) => {
  const shell = untilLate({shell: box, now, latest: now() + REPORT_MS})
  const signal = await freshSignal({shell, pause, now})
  const records = {boxScan: await readRecord({shell, file: LAST_SCAN_FILE}),
    installScan: await readRecord({shell, file: SCAN_RECORD_FILE})}
  if (!signal) return {frequencies: [], lastScan: null, ...records, log: await logLines(shell)}
  const muxes = (await readJson({shell, command: MUXES_COMMAND}))?.entries ?? []
  return {
    frequencies: frequencyFacts({groups: signal.groups ?? [], muxes}),
    lastScan: await readJson({shell, command: SCAN_COMMAND}),
    ...records,
    log: await logLines(shell),
  }
}

export const frequencyFacts = ({groups, muxes}) => {
  const ofMux = muxes.filter(muxFrequency).map((mux) => ({
    frequency: muxFrequency(mux), onid: mux.onid, tsid: mux.tsid, scanned: mux.scan_result === 1,
    services: mux.num_svc, channels: mux.num_chn, enabled: Number(mux.enabled) > 0,
  }))
  const frequencies = new Set([...ofMux, ...groups].map(({frequency}) => frequency))
  return [...frequencies].sort((a, b) => a - b).map((frequency) => ({
    ...ofMux.find((mux) => mux.frequency === frequency),
    ...signalFacts(groups.find((group) => group.frequency === frequency)),
    frequency,
  }))
}

const untilLate = ({shell, now, latest}) => ({
  run: async (command, options) => now() < latest ? shell.run(command, options) : {},
})

const signalFacts = (group) => group && {names: group.names, checked: group.checked,
  locked: group.locked, strength: group.strength, errorsLastHour: group.errors}

const freshSignal = async ({shell, pause, now}) => {
  const deadline = now() + CHECK_MS
  let signal = await readJson({shell, command: GROUPS_COMMAND})
  if (!signal?.tuner_free) return signal
  await outputOf({shell, command: CHECK_COMMAND})
  do {
    await pause(POLL_MS)
    signal = await readJson({shell, command: GROUPS_COMMAND}) ?? signal
  } while (signal.checking && now() < deadline)
  return signal
}

const readRecord = ({shell, file}) => readJson({shell, command: `cat ${file} 2>/dev/null`})

const logLines = async (shell) =>
  (await outputOf({shell, command: LOG_COMMAND})).split('\n').filter(Boolean)

const readJson = async ({shell, command}) => {
  try {
    return JSON.parse(await outputOf({shell, command}))
  } catch {
    return null
  }
}

const outputOf = async ({shell, command}) => {
  const {output} = await shell.run(command, {timeoutMs: COMMAND_MS}).catch(() => ({}))
  return output || ''
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
