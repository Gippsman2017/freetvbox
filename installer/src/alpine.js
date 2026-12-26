import * as box from './box.js'
import {withAdvice} from './ui.js'

const BUILD_TIMEOUT_MS = 900000
const MIRROR_TIMEOUT_MS = 10000

export const OFFLINE_MESSAGE = 'This computer can\'t reach the servers that the box downloads from.'
export const OFFLINE_QUESTION = 'Install without the internet check?'

export const requireInternet = async ({shell, ui, storage, payload, ignore = false,
  fetchImpl = fetch}) => {
  const urls = mirrorUrls(payload.data['bootstrap-alpine.sh'])
  if (ignore || !urls.length) return
  if (!storage.drive && await hasAlpine(shell)) return
  if (await anyReplies({urls, fetchImpl})) return
  if (ui.interactive?.()) {
    ui.warn(OFFLINE_MESSAGE)
    if (await ui.confirm(OFFLINE_QUESTION)) return
  }
  throw withAdvice(new Error(OFFLINE_MESSAGE), 'Nothing was changed. Check that the internet ' +
    'works in your home, then run install again. If the internet works for the box and only this ' +
    'computer is blocked, run install again with --skip-internet-check.')
}

export const mirrorUrls = (script) => {
  const text = String(script ?? '')
  const [, release] = /^release=\$\{ALPINE_RELEASE:-(.+)\}$/m.exec(text) ?? []
  const [, mirrors] = /^mirrors="(.+)"$/m.exec(text) ?? []
  if (!release || !mirrors) return []
  return mirrors.split(' ').map((mirror) => `${mirror}/${release}/main/armv7/APKINDEX.tar.gz`)
}

export const bootstrapAlpine = async ({shell, timezone, isUnconfirmed = false}) => {
  const {code, output} = await shell.run(bootstrapCommand({timezone}), {timeoutMs: BUILD_TIMEOUT_MS})
  if (code !== 0 || !/BOOTSTRAP DONE/.test(output)) {
    throw buildProblem({output, isUnconfirmed})
  }
  return {isUpdated: !/BOOTSTRAP NOT_UPDATED/.test(output)}
}

export const bootstrapCommand = ({timezone, now = new Date()}) => {
  const zone = timezone || Intl.DateTimeFormat().resolvedOptions().timeZone || 'UTC'
  const epoch = Math.floor(now.getTime() / 1000)
  const iso = now.toISOString()
  const utc = iso.slice(0, 19).replace('T', ' ')
  const stamp = `${iso.slice(5, 7)}${iso.slice(8, 10)}${iso.slice(11, 13)}${iso.slice(14, 16)}` +
    `${iso.slice(0, 4)}.${iso.slice(17, 19)}`
  return `TIMEZONE='${zone.replace(/'/g, '')}' COMPUTER_EPOCH=${epoch} COMPUTER_UTC='${utc}' ` +
    `COMPUTER_STAMP=${stamp} sh ${box.DATA_DIR}/bootstrap-alpine.sh 2>&1 | tail -4`
}

const hasAlpine = async (shell) => {
  const {output} = await shell.run(
    `[ -f ${box.DATA_DIR}/alpine/lib/apk/db/installed ] && echo ALPINE`)
  return /ALPINE/.test(output)
}

const anyReplies = ({urls, fetchImpl}) => Promise.any(urls.map((url) =>
  fetchImpl(url, {method: 'HEAD', signal: AbortSignal.timeout(MIRROR_TIMEOUT_MS)})))
  .then(() => true, () => false)

const buildProblem = ({output, isUnconfirmed}) => {
  if (/STOP no Alpine mirror/.test(output)) {
    return withAdvice(new Error('The box couldn\'t download from any Alpine server.'),
      `${INTERNET_ADVICE}${isUnconfirmed ? WAY_BACK : ''}`)
  }
  return withAdvice(new Error(`Building Alpine failed: ${output.split('\n').pop()}`),
    /STOP damaged file/.test(output) ? DAMAGED_ADVICE : INTERNET_ADVICE)
}

const DAMAGED_ADVICE = 'Connect the box to the internet, so that the repair can download the ' +
  'file again. Run install again.'

const INTERNET_ADVICE = 'The box needs internet access over HTTPS (port 443) to ' +
  'dl-cdn.alpinelinux.org, and this computer\'s clock must be right. Run install again.'

const WAY_BACK = ' To go back to Service Mode instead, switch the box off and on at the wall.'
