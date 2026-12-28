import {driveScript, MARK_TEXT, WORK_DIR} from './drive-script.js'
import {DRIVE_GUIDE, KINDS, PROBLEMS, STOPPED_PART_WAY, UNKNOWN, dataLine, driveName,
  eraseAdvice, eraseWarning, eraseWordFor, isEraseAgreed} from './drive-words.js'
import {ERASE_STOPPED, SET_UP_STOPPED} from './stopped-lines.js'
import {withAdvice} from './ui.js'

export const DRIVE_WORD = 'set up'
export const DRIVE_QUESTION = `Type "${DRIVE_WORD}" to go on: `
export const UNTRIED = 'This feature is currently untested.'
export const HELPER_LINE = 'Use a current AI model as an assistant. Give it the guide and each ' +
  'message you see here, and stop if something doesn\'t match.'
export const BIG_DRIVE_LINE = 'This drive is bigger than 1 TB. Some owners couldn\'t get a 2 TB ' +
  'drive to work with the Fetch software.'

export const inspectDrive = async ({shell, onReading = () => {}, ...timing}) => {
  await uploadScript({shell})
  const {output} = await shell.run(`sh ${SCRIPT_FILE} look`, {timeoutMs: LOOK_MS})
  const seen = parseLines(output)
  if (seen.stop) throw problemOf(seen.stop)
  if (!['unread', 'used', 'unfinished'].includes(seen.state) || !seen.sectors) throw unknownStop()
  const drive = {state: 'empty', model: seen.model, sectors: seen.sectors, name: driveName(seen),
    isBig: Number(seen.sectors) > ONE_TB_SECTORS}
  if (seen.state === 'unfinished') return {...drive, state: 'unfinished'}
  onReading()
  if (seen.state === 'unread' && await isEmpty({shell, timing})) return drive
  return {...drive, state: 'used', ...await sortData({shell, timing})}
}

const isEmpty = async ({shell, timing}) => {
  const run = await startScript({shell, args: 'read', ...timing})
  return run.reach('done').then(() => true, (error) => {
    if (error.code !== 'drive-not-empty') throw error
    return false
  })
}

const sortData = async ({shell, timing}) => {
  const run = await startScript({shell, args: 'sort', ...timing})
  const {kinds, trace, cut, print} = await run.reach('done')
  if (!PRINT.test(print) || !trace || !cut) throw unknownStop()
  return {kinds, hasFetchTrace: trace !== 'no', isCut: cut !== 'no' && !kinds.length, print}
}

export const agreeInTerminal = async ({ui, drive}) => {
  if (drive.state === 'used') return agreeToErase({ui, drive})
  ui.title(drive.state === 'unfinished' ? 'Unfinished hard drive' : 'Empty hard drive')
  ui.table([
    ['Hard drive', drive.name],
    ['State', drive.state === 'unfinished'
      ? 'an earlier set-up by this installer didn\'t finish' : 'empty'],
  ])
  ui.line()
  ui.warn(UNTRIED)
  if (drive.isBig) ui.warn(BIG_DRIVE_LINE)
  ui.info('The installer can prepare this drive now, then install Freetvbox on it.')
  ui.info(HELPER_LINE)
  ui.info(`Guide: ${DRIVE_GUIDE}`)
  ui.line()
  if (!ui.interactive()) throw needsPerson()
  const answer = await ui.ask(DRIVE_QUESTION)
  return answer?.trim().toLowerCase() === DRIVE_WORD
}

const agreeToErase = async ({ui, drive}) => {
  ui.title(drive.isCut ? 'Finish erasing this hard drive?' : 'Erase this hard drive?')
  ui.table([['Hard drive', drive.name], ['On it', dataLine(drive)]])
  ui.line()
  ui.warn(eraseWarning(drive))
  if (drive.isBig) ui.warn(BIG_DRIVE_LINE)
  ui.warn(UNTRIED)
  ui.info(eraseAdvice(drive))
  ui.info(`Guide: ${DRIVE_GUIDE}`)
  ui.line()
  if (!ui.interactive()) throw needsPersonToErase(drive)
  return isEraseAgreed({drive, typed: await ui.ask(eraseQuestion(eraseWordFor(drive)))})
}

export const eraseQuestion = (word) => `Type "${word}" to erase it, or press Enter to stop: `

export const setUpDrive = async ({shell, ui, drive, ...timing}) => {
  if (!/^[\w .-]*$/.test(drive.model) || !/^\d+$/.test(drive.sectors)) throw unknownStop()
  if (drive.state === 'used') return eraseAndSetUp({shell, ui, drive, timing})
  await uploadScript({shell})
  let run
  await ui.step('Check again that the hard drive is empty', async () => {
    run = await startScript({shell, args: `prepare ${drive.sectors} '${drive.model}'`, ...timing})
    await run.reach('ready')
  })
  try {
    await ui.step('Set up the hard drive', () => run.go('test'))
    await ui.step('Write and read a test file on the hard drive', () => run.reach('done'))
  } catch (error) {
    throw drive.state === 'unfinished' ? Object.assign(error, {stoppedLine: SET_UP_STOPPED}) : error
  }
  await shell.run(`rm -rf ${WORK_DIR}`)
}

const eraseAndSetUp = async ({shell, ui, drive, timing}) => {
  if (!PRINT.test(drive.print)) throw unknownStop()
  await uploadScript({shell})
  let run
  await ui.step('Check the hard drive again', async () => {
    run = await startScript({shell, ...timing,
      args: `erase ${drive.sectors} '${drive.model}' ${drive.print}`})
    await run.reach('ready')
  })
  try {
    await ui.step('Erase the hard drive', () => run.go('write'))
    await ui.step('Set up the hard drive', () => run.reach('test'))
    await ui.step('Write and read a test file on the hard drive', () => run.reach('done'))
  } catch (error) {
    throw Object.assign(error, {stoppedLine: ERASE_STOPPED})
  }
  await shell.run(`rm -rf ${WORK_DIR}`)
}

export const markCommand = ({root = ''} = {}) => 'dd if=' + `${root}/dev/sda bs=4096 skip=255 ` +
  `count=1 2>/dev/null | tr -d '\\000' | grep -q '^${MARK_TEXT}' && echo UNFINISHED; true`

const PRINT = /^[0-9a-f]{32}$/
const SCRIPT_FILE = `${WORK_DIR}/run.sh`
const LOG_FILE = `${WORK_DIR}/log`
const GO_FILE = `${WORK_DIR}/go`
const LOOK_MS = 120000
const SILENT_MS = 900000
const POLL_MS = 2000
const ONE_TB_SECTORS = 1953525168
const STAGES = ['check', 'ready', 'erase', 'write', 'test', 'done']

const uploadScript = async ({shell}) => {
  await shell.run(`mkdir -p ${WORK_DIR}`)
  await shell.upload({data: Buffer.from(driveScript()), path: SCRIPT_FILE})
}

const startScript = async ({shell, args, pollMs = POLL_MS, silentMs = SILENT_MS}) => {
  const {code} = await shell.run(`rm -f ${LOG_FILE} ${GO_FILE}; setsid sh ${SCRIPT_FILE} ${args} ` +
    `</dev/null >${LOG_FILE} 2>&1 & sleep 1; [ -f ${LOG_FILE} ]`)
  if (code !== 0) throw unknownStop()
  const reach = (stage) => waitForStage({shell, stage, pollMs, silentMs,
    lostAdvice: stage === 'ready' ? LOST_BEFORE_GO : LOST_ADVICE})
  const go = async (stage) => {
    await shell.run(`: > ${GO_FILE}`).catch((error) => { throw withAdvice(error, LOST_ADVICE) })
    return reach(stage)
  }
  return {reach, go}
}

const waitForStage = async ({shell, stage, pollMs, silentMs, lostAdvice}) => {
  let last = ''
  let changedAt = Date.now()
  let endedBefore = false
  for (;;) {
    const {output} = await shell.run(`cat ${LOG_FILE}; ` +
      `grep -q freetvbox-drive "/proc/$(cat ${WORK_DIR}/pid)/cmdline" 2>/dev/null || echo ENDED`)
      .catch((error) => { throw withAdvice(error, lostAdvice) })
    const seen = parseLines(output)
    if (STAGES.indexOf(seen.stage) >= STAGES.indexOf(stage)) return seen
    if (seen.stop) throw problemOf({...seen.stop, stage: seen.stage})
    if (output !== last) changedAt = Date.now()
    last = output
    if ((seen.ended && endedBefore) || Date.now() - changedAt > silentMs) {
      throw problemOf({code: 'unknown', stage: seen.stage})
    }
    endedBefore = seen.ended
    await new Promise((resolve) => setTimeout(resolve, pollMs))
  }
}

const parseLines = (output) => {
  const valueOf = (name) => output.split('\n').map((line) => line.trim())
    .filter((line) => line.startsWith(`${name} `)).pop()?.slice(name.length + 1)
  const [code, ...detail] = valueOf('STOP')?.split(' ') ?? []
  return {stop: code && {code, detail: detail.join(' ').trim()}, stage: valueOf('STAGE'),
    state: valueOf('STATE'), sectors: valueOf('SECTORS'), model: valueOf('MODEL') ?? '',
    kinds: valueOf('KIND')?.split(' ').filter((kind) => KINDS.includes(kind)) ?? [],
    trace: valueOf('TRACE'), cut: valueOf('CUT'), print: valueOf('PRINT'),
    ended: /^ENDED$/m.test(output)}
}

const LOST_ADVICE = 'The set-up can still be running on the box. Leave the box on for 5 ' +
  'minutes, then run install again.'
const LOST_BEFORE_GO = 'The set-up didn\'t start. Check the network cable, wait 5 minutes, then ' +
  'run install again.'
export const problemOf = ({code, detail, stage}) => {
  const [message, unchangedAdvice] = PROBLEMS[code] ?? UNKNOWN
  const hasWritten = ['erase', 'write', 'test', 'done'].includes(stage)
  const advice = hasWritten ? STOPPED_PART_WAY : unchangedAdvice
  const shownDetail = code === 'unknown-port' ? detail : ''
  return Object.assign(withAdvice(new Error(message), `${advice}${shownDetail}`),
    {code: `drive-${code}`, detail})
}

export const shortProblemOf = (error) => {
  const code = error?.code
  if (typeof code !== 'string' || !code.startsWith('drive-')) return null
  const [message] = PROBLEMS[code.slice('drive-'.length)] ?? UNKNOWN
  if (message === PROBLEMS['keep-drive'][0]) return 'Can’t use this hard drive'
  return code === 'drive-no-drive' ? 'No hard drive found' : 'Hard drive problem'
}

const unknownStop = () => problemOf({code: 'unknown', detail: ''})

const needsPerson = () => Object.assign(withAdvice(
  new Error('Someone has to agree to set up a hard drive.'),
  'Run the command in a terminal window without --yes.'), {code: 'drive-needs-person'})

const needsPersonToErase = (drive) => Object.assign(withAdvice(
  new Error('The hard drive isn\'t empty, and --yes never erases a drive.'),
  'Run the command in a terminal window without --yes. To erase the drive, type ' +
  `"${eraseWordFor(drive)}" when it asks.`), {code: 'drive-needs-person'})
