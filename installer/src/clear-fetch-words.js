import {countWords} from './source-choice.js'

export const CLEAR_WORD = 'delete'
export const CLEAR_TITLE = 'Delete old Fetch recordings'
export const CLEAR_COMMAND = 'delete-fetch-recordings'
export const CLEAR_QUESTION = `Type "${CLEAR_WORD}" to delete them, or press Enter to stop: `
export const CLEAR_WARNING = 'You can\'t undo this. If you uninstall Freetvbox later, the Fetch ' +
  'software won\'t have these recordings.'
export const CLEAR_KEEPS = 'Everything you recorded with Freetvbox stays. Recordings you already ' +
  'brought in from Fetch stay too.'

export const isClearAgreed = (typed) =>
  typeof typed === 'string' && typed.trim().toLowerCase() === CLEAR_WORD

export const bringInFirst = (waiting) => {
  if (waiting === 0) return null
  const which = waiting ? `${waiting} of these can still come into Freetvbox` :
    'Some of these may still be able to come into Freetvbox'
  return `${which}. To keep any, bring them in first.`
}

export const spaceWords = (bytes) => {
  const gb = bytes / BYTES_PER_GB
  if (gb >= 10) return `${Math.round(gb)} GB`
  return gb >= 0.1 ? `${gb.toFixed(1)} GB` : 'less than 0.1 GB'
}

export const clearSummary = ({recordings, bytes}) =>
  `${countWords(recordings, 'recording')}. You get about ${spaceWords(bytes)} back.`

export const freeLine = ({freeKb, sizeKb}) =>
  `${spaceWords(freeKb * 1024)} of ${spaceWords(sizeKb * 1024)} is free now.`

export const otherFetchLine = ({staysBytes = 0}) => staysBytes < BYTES_PER_GB ? null
  : `Other files of the Fetch software take up ${spaceWords(staysBytes)}. They stay on the hard drive.`

export const clearProblem = (code) => PROBLEMS[code] ?? PROBLEMS.unknown

const BYTES_PER_GB = 1024 ** 3
const REPORT = 'Run this command again. If you see this again, run "freetvbox doctor <address>" and ' +
  'add its output to a bug report.'

const PROBLEMS = {
  'not-installed': ['Freetvbox isn\'t installed on this box.', 'Install Freetvbox first, then try again.'],
  'not-mounted': ['The hard drive isn\'t ready.', 'Switch the box off and on at the wall, wait 2 ' +
    'minutes, then run this command again.'],
  link: ['The Fetch recordings folder is a link to another place, so nothing was deleted.',
    'To get help, run "freetvbox doctor <address>" and add its output to a bug report.'],
  uninstalling: ['An uninstall is waiting on this box, so nothing was deleted.',
    'Finish the uninstall first.'],
  'not-deleted': ['A Fetch recording couldn\'t be deleted.', REPORT],
  ended: ['The box stopped before every Fetch recording was deleted.',
    'Wait until the TV shows Freetvbox. Run this command again to delete the rest.'],
  lost: ['The connection to the box dropped.', 'The box can still be deleting the recordings. ' +
    'Leave it on. Run this command again to see what\'s left.'],
  unknown: ['The Fetch recordings couldn\'t be read.', REPORT],
}
