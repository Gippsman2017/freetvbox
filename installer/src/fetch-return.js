import * as box from './box.js'
import {IMPORT_DIR_ON_HOST, RELINK_HOLD_DIR} from './fetch-recordings.js'
import {hasOurTokens, validateOriginal} from './memconfig.js'
import {withAdvice} from './ui.js'

export const FETCH_RUNLEVEL = '1'

export const canGoBackToFetch = async ({shell, found}) =>
  !await returnProblem({shell, found}).catch(() => true)

export const returnProblem = async ({shell, found}) => {
  const {output} = await shell.run(returnStateCommand())
  const lines = output.split('\n').map((line) => line.trim())
  const has = (word) => lines.includes(word)
  const {values, copies, copiesMatch} = await box.readEnvironment(shell)
  if (copies.some(isSetForFetchWithMemory)) return settingsChanged()
  const isOlder = areOlderCopies(copies)
  const isStock = isOlder || (copiesMatch && values.RUNLEVEL === SERVICE_RUNLEVEL &&
    hasStockMemory(values.MEMCONFIG))
  if (!isStock || !has('complete') || !has('service-mode') || has('running')) return unusualStart()
  if (has('uninstalling') || has('moved') || found.legacyHome || found.legacyData) return filesInTheWay()
  if (isOlder && has('ours')) return filesOnOlderBox()
  if (!found.installed) return null
  const isOriginal = lines.includes(`original=${values.MEMCONFIG}`)
  return isOriginal && has('mounted') ? null : filesInTheWay()
}

export const returnStateCommand = ({root = ''} = {}) => [
  `home=${root}${box.INSTALL_DIR}`,
  `level=$(tr ' ' '\\n' < ${root}/proc/cmdline | grep '^runlevel=' | tail -n 1)`,
  `[ "$level" = runlevel=${SERVICE_RUNLEVEL} ] && ! grep -q LD_PRELOAD= ${root}/proc/cmdline && ` +
    'echo service-mode',
  'pidof freetvboxd > /dev/null 2>&1 && echo running',
  `{ [ -e $home ] || [ -e ${root}${box.DATA_DIR} ]; } && echo ours`,
  '[ -e $home/uninstall/requested ] && echo uninstalling',
  `grep -q ' ${box.MOUNT_POINT} ' ${root}/proc/mounts && echo mounted`,
  `[ -n "$(find ${root}${IMPORT_DIR_ON_HOST} ${root}${RELINK_HOLD_DIR} -type f 2>/dev/null | ` +
    'head -n 1)" ] && echo moved',
  'echo "original=$(cat $home/memconfig.original 2>/dev/null)"',
  'echo complete',
].join('; ')

export const hasNoMemorySetting = ({MEMCONFIG}) => MEMCONFIG === undefined

export const areOlderCopies = (copies) => copies.every((copy) => hasNoMemorySetting(copy) &&
  [SERVICE_RUNLEVEL, FETCH_RUNLEVEL].includes(copy.RUNLEVEL)) &&
  box.sameApartFrom({copies, names: ['RUNLEVEL']})

export const isSetForFetchWithMemory = (copy) => copy.RUNLEVEL === FETCH_RUNLEVEL &&
  !hasNoMemorySetting(copy)

export const settingsChanged = () => withAdvice(
  Object.assign(new Error('The start-up settings of the box changed, so the box wasn\'t restarted.'),
    {code: SETTINGS_CHANGED}),
  'Leave the box on. Don\'t switch it off at the wall. To get help, run "freetvbox doctor ' +
    '<address>" and add its output to a bug report.')

export const SETTINGS_CHANGED = 'settings-changed'

const SERVICE_RUNLEVEL = '4'

const hasStockMemory = (memconfig) => !validateOriginal(memconfig) && !hasOurTokens(memconfig)

export const unusualStart = () => withAdvice(
  new Error('The start-up settings of the box aren\'t the usual ones of Service Mode.'),
  'Nothing was changed. Switch the box off and on at the wall, then try again. If you see this ' +
    'again, run "freetvbox doctor <address>" and add its output to a bug report.')

const filesOnOlderBox = () => withAdvice(
  new Error('This box has files of Freetvbox but no memory setting, so it can\'t go back to Fetch from here.'),
  'Nothing was changed. To get help, run "freetvbox doctor <address>" and add its output to a bug report.')

const filesInTheWay = () => withAdvice(new Error('This box can\'t go back to Fetch from this page.'),
  'Nothing was changed. Finish the install first, then choose Uninstall.')
