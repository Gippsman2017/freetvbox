import * as box from './box.js'
import {withoutBody} from './http-reply.js'

export const INSTALL_HOLD_FILE = `${box.DATA_DIR}/installing`
export const HEARTBEAT_MS = 30000
const CALL_TIMEOUT_MS = 5000
const RELEASE_TIMEOUT_MS = 15000

export const holdTvCommand = () =>
  `mkdir -p ${box.DATA_DIR} && date +%s > ${INSTALL_HOLD_FILE} && sync`

export const releaseTvCommand = () => `rm -f ${INSTALL_HOLD_FILE}; sync`

export const stopTvCommand = () => `[ ! -f ${INSTALL_HOLD_FILE} ] || ` +
  `echo stopped > ${INSTALL_HOLD_FILE}; sync`

export const holdTvDuring = async ({shell, work, beatMs = HEARTBEAT_MS, call = callBox}) => {
  const tvHold = createTvHold({shell, beatMs, call})
  try {
    const result = await work(tvHold)
    await tvHold.release()
    return result
  } catch (error) {
    await (error.keepsTv ? tvHold.release() : tvHold.stop())
    throw error
  }
}

export const createTvHold = ({shell, beatMs = HEARTBEAT_MS, call = callBox}) => {
  const target = {shell, host: null}
  let timer = null
  const beat = () => call({host: target.host, action: 'beat'})
  const end = async ({action, command}) => {
    clearInterval(timer)
    timer = null
    await Promise.all([
      target.host && call({host: target.host, action}),
      target.shell?.run(command, {timeoutMs: RELEASE_TIMEOUT_MS}).catch(() => null),
    ])
  }
  return {
    hold: async () => {
      const {code} = await target.shell.run(holdTvCommand())
      if (code !== 0) throw new Error('Could not write the install flag on the box.')
    },
    useShell: (next) => {
      target.shell = next
    },
    beatAt: (host) => {
      target.host = host
      if (!timer) timer = setInterval(beat, beatMs)
      beat()
    },
    release: () => end({action: 'done', command: releaseTvCommand()}),
    stop: () => target.host ? end({action: 'stopped', command: stopTvCommand()})
      : end({action: 'done', command: releaseTvCommand()}),
  }
}

const callBox = ({host, action}) => fetch(`http://${host}:9990/install-hold/${action}`,
  {signal: AbortSignal.timeout(CALL_TIMEOUT_MS)}).then(withoutBody).catch(() => null)
