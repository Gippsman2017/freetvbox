import {CONNECTION_FAILED} from './ssh.js'
import {LOG_FILE, SCRIPT_FILE, WORK_DIR, clearScript} from './clear-fetch-script.js'
import {CLEAR_KEEPS, CLEAR_QUESTION, CLEAR_WARNING, clearProblem, freeLine, isClearAgreed,
  otherFetchLine, spaceWords} from './clear-fetch-words.js'
import {withAdvice} from './ui.js'

export const readFetchFiles = async ({shell}) => {
  await uploadScript({shell})
  const reply = await shell.run(`sh ${SCRIPT_FILE} look`, {timeoutMs: LOOK_MS})
  if (reply.code === CONNECTION_FAILED) throw problemOf('lost')
  await removeScript({shell})
  const seen = parseLines(reply.output)
  if (seen.STOP) throw problemOf(seen.STOP)
  if (!('END' in seen)) throw problemOf('unknown')
  return {recordings: Number(seen.RECORDINGS), files: Number(seen.FILES), bytes: Number(seen.BYTES),
    staysBytes: Number(seen.STAYS) || 0, freeKb: Number(seen.FREE), sizeKb: Number(seen.SIZE)}
}

export const clearFetchFiles = async ({shell, ui, typed = null, dryRun = false, ...timing}) => {
  const found = await ui.step('Look for old Fetch recordings', () => readFetchFiles({shell}))
  if (!found.files) return {isEmpty: true, freeKb: found.freeKb}
  if (typed === null) showFound({ui, found})
  if (dryRun) return {dryRun: true}
  if (!isClearAgreed(typed ?? await askInTerminal({ui}))) {
    if (typed === null) return {cancelled: true}
    throw withAdvice(new Error('The word to delete the recordings wasn\'t typed.'),
      'Search for the box again and choose it.')
  }
  const {FREE} = await ui.step('Delete the old Fetch recordings',
    () => deleteOnBox({shell, ui, found, ...timing}))
  await removeScript({shell}).catch(() => {})
  return {recordings: found.recordings, bytes: found.bytes, staysBytes: found.staysBytes,
    freeKb: Number(FREE)}
}

export const recordingSpaceCommand = ({fetchFolder, ownFolder, otherFolders}) => [
  ...[fetchFolder, ownFolder, ...otherFolders].map((folder) =>
    `du -sk ${folder} 2>/dev/null | awk '{ print "KB " $1 }' | grep . || echo KB -`),
  `[ ! -d ${fetchFolder} ] || echo "FILES $(find ${fetchFolder} -type f 2>/dev/null | wc -l)"`
].join('; ')

export const parseRecordingSpace = (output) => {
  const [fetchGb = null, freetvboxGb = null, hyhlshareGb = null, pvodGb = null] = output.split('\n')
    .map((line) => /^KB (\d+|-)$/.exec(line.trim())?.[1]).filter(Boolean)
    .map((size) => size === '-' ? null : Number((Number(size) / 1048576).toFixed(1)))
  const files = /^FILES +(\d+)$/m.exec(output)?.[1]
  return {fetchGb, fetchFiles: files ? Number(files) : null, freetvboxGb, hyhlshareGb, pvodGb}
}

const LOOK_MS = 120000
const POLL_MS = 2000
const LOST_MS = 300000

const uploadScript = async ({shell}) => {
  await shell.run(`mkdir -p ${WORK_DIR}`)
  await shell.upload({data: Buffer.from(clearScript()), path: SCRIPT_FILE})
}

const removeScript = ({shell}) => shell.run(`${IS_RUNNING} || rm -rf ${WORK_DIR}`)

const showFound = ({ui, found}) => {
  ui.table([['Old Fetch recordings', String(found.recordings)],
    ['Space you get back', spaceWords(found.bytes)], ['Hard drive', freeLine(found)]])
  ui.line()
  ui.warn(CLEAR_WARNING)
  ui.info(CLEAR_KEEPS)
  if (otherFetchLine(found)) ui.info(otherFetchLine(found))
  ui.info('To keep any of these, run "freetvbox bring-in <address>" first.')
  ui.line()
}

const askInTerminal = async ({ui}) => {
  if (!ui.interactive()) {
    throw Object.assign(withAdvice(new Error('Someone has to agree, and --yes never deletes Fetch recordings.'),
      'Run the command in a terminal window without --yes.'), {code: 'clear-needs-person'})
  }
  return await ui.ask(CLEAR_QUESTION) ?? ''
}

const deleteOnBox = async ({shell, ui, found, pollMs = POLL_MS, lostMs = LOST_MS, now = Date.now}) => {
  await uploadScript({shell})
  await shell.run(`${IS_RUNNING} || { setsid sh ${SCRIPT_FILE} clear ` +
    `</dev/null >${LOG_FILE} 2>&1 & sleep 1; }`).catch(() => {})
  const state = {answeredAt: now(), hasEnded: false, shown: 0}
  for (;;) {
    const seen = await askProgress({shell})
    if (!seen && now() - state.answeredAt > lostMs) throw problemOf('lost')
    if (seen) state.answeredAt = now()
    if (seen && 'DONE' in seen) return seen
    if (seen?.STOP) throw problemOf(seen.STOP)
    if (seen && 'ENDED' in seen && state.hasEnded) throw problemOf('ended')
    if (seen) state.hasEnded = 'ENDED' in seen
    if (seen?.DELETED) showDeleted({ui, found, state, words: seen.DELETED})
    await new Promise((resolve) => setTimeout(resolve, pollMs))
  }
}

const IS_RUNNING = `grep -q freetvbox-clear "/proc/$(cat ${WORK_DIR}/pid 2>/dev/null)/cmdline" 2>/dev/null`

const askProgress = async ({shell}) => {
  const {output} = await shell.run(`tail -n 4 ${LOG_FILE} 2>/dev/null; ` +
    `if ${IS_RUNNING}; then echo RUNNING; else echo ENDED; fi`).catch(() => ({output: ''}))
  const seen = parseLines(output)
  return 'RUNNING' in seen || 'ENDED' in seen ? seen : null
}

const showDeleted = ({ui, found, state, words}) => {
  const [done, bytes] = words.split(' ').map(Number)
  if (done === state.shown) return
  state.shown = done
  const total = Math.max(found.recordings, done)
  ui.progress({kind: 'clear', done, total, freed: spaceWords(bytes),
    text: `${done} of ${total} deleted, ${spaceWords(bytes)} back`})
}

const parseLines = (output) => Object.fromEntries(output.split('\n')
  .map((line) => /^([A-Z]+)(?: (.*))?$/.exec(line.trim())).filter(Boolean)
  .map(([, name, value = '']) => [name, value]))

const problemOf = (code) => {
  const [message, advice] = clearProblem(code)
  return Object.assign(withAdvice(new Error(message), advice), {code: `clear-${code}`})
}
