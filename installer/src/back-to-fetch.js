import * as box from './box.js'
import {IMPORT_DIR_ON_HOST, RELINK_HOLD_DIR} from './fetch-recordings.js'
import {connectToBox} from './install.js'
import {hasOurTokens, validateOriginal} from './memconfig.js'
import {anotherBox, sameMac} from './same-box.js'
import {withAdvice} from './ui.js'

const FETCH_RUNLEVEL = '1'
const SERVICE_RUNLEVEL = '4'

export const goBackToFetch = async ({host, mac, ui, connect = connectToBox}) => {
  const shell = await connect({host, ui})
  try {
    const found = await box.describeBox(shell)
    if (!sameMac(found.mac, mac)) throw anotherBox()
    const problem = await returnProblem({shell, found})
    if (problem) throw problem
    await startFetchNext({shell})
    await shell.run('sync; setsid sh -c "sleep 2; reboot" < /dev/null > /dev/null 2>&1 &')
      .catch(() => {})
    return {isRestarting: true}
  } finally {
    shell.close?.()
  }
}

export const canGoBackToFetch = async ({shell, found}) =>
  !await returnProblem({shell, found}).catch(() => true)

export const returnStateCommand = ({root = ''} = {}) => [
  `home=${root}${box.INSTALL_DIR}`,
  `level=$(tr ' ' '\\n' < ${root}/proc/cmdline | grep '^runlevel=' | tail -n 1)`,
  `[ "$level" = runlevel=${SERVICE_RUNLEVEL} ] && ! grep -q LD_PRELOAD= ${root}/proc/cmdline && ` +
    'echo service-mode',
  'pidof freetvboxd > /dev/null 2>&1 && echo running',
  '[ -e $home/uninstall/requested ] && echo uninstalling',
  `grep -q ' ${box.MOUNT_POINT} ' ${root}/proc/mounts && echo mounted`,
  `[ -n "$(find ${root}${IMPORT_DIR_ON_HOST} ${root}${RELINK_HOLD_DIR} -type f 2>/dev/null | ` +
    'head -n 1)" ] && echo moved',
  'echo "original=$(cat $home/memconfig.original 2>/dev/null)"',
  'echo complete',
].join('; ')

const startFetchNext = async ({shell}) => {
  const {values: before} = await box.readEnvironment(shell)
  const after = await box.writeEnvironmentValue({shell, name: 'RUNLEVEL', value: FETCH_RUNLEVEL})
  if (after.MEMCONFIG === before.MEMCONFIG) return
  throw new Error('The start-up settings changed during the write, so the box wasn\'t restarted.')
}

const returnProblem = async ({shell, found}) => {
  const {output} = await shell.run(returnStateCommand())
  const lines = output.split('\n').map((line) => line.trim())
  const has = (word) => lines.includes(word)
  const {values, copiesMatch} = await box.readEnvironment(shell)
  const isStock = copiesMatch && values.RUNLEVEL === SERVICE_RUNLEVEL &&
    !validateOriginal(values.MEMCONFIG) && !hasOurTokens(values.MEMCONFIG)
  if (!isStock || !has('complete') || !has('service-mode') || has('running')) return unusualStart()
  if (has('uninstalling') || has('moved') || found.legacyHome || found.legacyData) return filesInTheWay()
  if (!found.installed) return null
  const isOriginal = lines.includes(`original=${values.MEMCONFIG}`)
  return isOriginal && has('mounted') ? null : filesInTheWay()
}

const unusualStart = () => withAdvice(
  new Error('The start-up settings of the box aren\'t the usual ones of Service Mode.'),
  'Nothing was changed. Switch the box off and on at the wall, then try again.')

const filesInTheWay = () => withAdvice(new Error('This box can\'t go back to Fetch from this page.'),
  'Nothing was changed. Finish the install first, then choose Uninstall.')
