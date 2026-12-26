import crypto from 'node:crypto'
import {posix} from 'node:path'
import {DATA_DIR} from './box.js'
import {withAdvice} from './ui.js'

export const RECEIVER_PATH = `${DATA_DIR}/copy-receiver`
export const PROGRESS_MS = 100

export const createCopy = ({shell, receiver, ui, files, path = RECEIVER_PATH, timing = {}}) => {
  const progress = createProgress({files, report: ui?.progress})
  const canStream = Boolean(receiver && shell.openStream)
  const state = {lane: null, lanesLeft: canStream ? LANES : 0}
  const useLane = async () => {
    state.lane ??= await openLane({shell, receiver, path, files, timing})
    return state.lane
  }
  const loseLane = async (error) => {
    const {lane} = state
    state.lane = null
    lane?.cut()
    const cleaned = await shell.run(lane ? endReceiverCommand({pid: lane.pid, path, files})
      : `rm -f ${path}`, {timeoutMs: CONTROL_MS}).catch((gone) => ({error: gone}))
    if (cleaned.error) throw boxGone(cleaned.error)
    state.lanesLeft = AGAIN.includes(error.code) ? state.lanesLeft - 1 : 0
    if (!state.lanesLeft && error.code !== 'full') ui?.info?.(slowNotice(error))
  }
  const sendFast = async (left) => {
    try {
      const lane = await useLane()
      await lane.send({files: left, onBytes: progress.streamed, onPlaced: (file) => {
        left.shift()
        progress.placed(file)
      }})
    } catch (error) {
      await loseLane(error)
      if (error.code === 'full') throw error
    }
  }
  const sendSlowly = async (left) => {
    for (const file of left) {
      await shell.upload({...file, onBytes: (bytes) => progress.streamed({file, bytes})})
      progress.placed(file)
    }
  }
  return {
    send: async (batch) => {
      const left = [...batch]
      const worthLane = state.lane || bytesOf(left) >= SMALL_BYTES
      while (worthLane && left.length && state.lanesLeft > 0) await sendFast(left)
      await sendSlowly(left)
    },
    close: () => {
      state.lane?.finish()
      state.lane = null
    },
  }
}

export const copyFiles = async ({files, ...options}) => {
  const copy = createCopy({files, ...options})
  try {
    await copy.send(files)
  } finally {
    copy.close()
  }
}

export const endReceiverCommand = ({pid, path, files}) => 'for try in 1 2 3 4 5; do ' +
  `grep -q ${path} /proc/${pid}/cmdline 2>/dev/null || break; kill -9 ${pid}; sleep 1; done; ` +
  `(rm -f ${partsIn({files, ending: `.${pid}.part`})} </dev/null >/dev/null 2>&1 &)`

export const removeOldPartsCommand = ({path, files}) =>
  `for part in ${partsIn({files, ending: '.part'})}; do pid=\${part%.part}; pid=\${pid##*.}; ` +
  `grep -q ${posix.basename(path)} "/proc/$pid/cmdline" 2>/dev/null || rm -f "$part"; done`

export const escapeBytes = (data) => {
  const out = Buffer.allocUnsafe(data.length * 2)
  let end = 0
  for (const byte of data) {
    if (UNSAFE[byte]) {
      out[end++] = ESCAPE
      out[end++] = byte ^ ESCAPE_FLIP
    } else out[end++] = byte
  }
  return out.subarray(0, end)
}

const LANES = 2
const SMALL_BYTES = 64 * 1024
const PIECE_BYTES = 64 * 1024
const READY_MS = 15000
const SILENT_MS = 30000
const SYNC_MS = 90000
const CONTROL_MS = 30000
const AGAIN = ['cut', 'silent']
const ESCAPE = 0x7d
const ESCAPE_FLIP = 0x20
const TELNET_COMMAND = 0xff
const RETURN = 0x0d
const NOTHING = 0x00
const UNSAFE = Uint8Array.from({length: 256},
  (_, byte) => Number([ESCAPE, TELNET_COMMAND, RETURN, NOTHING].includes(byte)))
const FULL_MESSAGE = 'The box has too little free space for the files.'

const slowNotice = ({code}) => `The fast copy stopped (${code ?? 'unknown'}). The rest goes the ` +
  'slower way.'

const partsIn = ({files, ending}) => [...new Set(files.map(({path}) => posix.dirname(path)))]
  .map((folder) => `${folder}/*${ending}`).join(' ')

const openLane = async ({shell, receiver, path, files, timing}) => {
  await shell.run(removeOldPartsCommand({path, files}))
  await shell.upload({data: receiver, path, mode: '755'})
  const stream = await shell.openStream(path)
  const replies = createReplies({stream, silentMs: timing.silentMs ?? SILENT_MS,
    syncMs: timing.syncMs ?? SYNC_MS})
  try {
    const pid = await replies.next({word: 'READY', timeoutMs: timing.readyMs ?? READY_MS})
    return createLane({stream, replies, pid})
  } catch (error) {
    stream.cut()
    throw copyError('The copy program did not start on the box.', 'no-start', error)
  }
}

const createLane = ({stream, replies, pid}) => {
  const sent = {bytes: 0}
  return {
    pid,
    cut: stream.cut,
    finish: () => stream.write(Buffer.from('END\n')).then(stream.end, stream.cut),
    send: async ({files, onBytes, onPlaced}) => {
      for (const file of [...files]) {
        const start = sent.bytes
        sent.bytes += file.data.length
        replies.onBytes((total) => onBytes({file, bytes: total - start}))
        writeFile({stream, file}).catch(() => {})
        await replies.next({word: 'OK', sentBytes: sent.bytes})
        onPlaced(file)
      }
    },
  }
}

const writeFile = async ({stream, file: {data, path, mode = '644'}}) => {
  const sum = crypto.createHash('sha256').update(data).digest('hex')
  const header = Buffer.from(`${mode} ${data.length} ${sum} ${path}\n`)
  await stream.write(escapeBytes(Buffer.concat([header, data.subarray(0, PIECE_BYTES)])))
  for (let at = PIECE_BYTES; at < data.length; at += PIECE_BYTES) {
    await stream.write(escapeBytes(data.subarray(at, at + PIECE_BYTES)))
  }
}

const createReplies = ({stream, silentMs, syncMs}) => {
  const state = {text: '', words: [], failure: null, waiter: null, timer: null, onBytes: null}
  const settle = () => {
    const {waiter} = state
    if (!waiter) return
    const at = state.words.findIndex(({word}) => word === waiter.word)
    if (at < 0 && !state.failure) return
    clearTimeout(state.timer)
    state.waiter = null
    if (at < 0) return waiter.reject(state.failure)
    waiter.resolve(state.words.splice(0, at + 1).pop().number)
  }
  const fail = (error) => {
    state.failure ??= error
    settle()
  }
  const restartTimer = () => {
    clearTimeout(state.timer)
    if (!state.waiter) return
    state.timer = setTimeout(() => fail(copyError('The box stopped answering.', 'silent')),
      state.waiter.timeoutMs)
  }
  const takeBytes = (total) => {
    if (total === state.waiter?.sentBytes) state.waiter.timeoutMs = syncMs
    state.onBytes?.(total)
  }
  const readLine = (line) => {
    const [, word, rest] = /^(READY|AT|OK|BYE|NO) (\d+|\w+ \d+)$/.exec(line) ?? []
    if (word === 'AT') takeBytes(Number(rest))
    else if (word === 'NO') fail(refusalOf(rest))
    else if (word) state.words.push({word, number: Number(rest)})
    if (word && state.waiter) restartTimer()
    settle()
  }
  stream.onData((data) => {
    const lines = `${state.text}${data.toString('latin1')}`.replace(/\r/g, '').split('\n')
    state.text = lines.pop().slice(-LINE_LIMIT)
    lines.forEach(readLine)
  })
  stream.onClose(() => fail(copyError('The connection of the copy closed.', 'cut')))
  return {
    onBytes: (listener) => { state.onBytes = listener },
    next: ({word, sentBytes, timeoutMs = silentMs}) => new Promise((resolve, reject) => {
      state.waiter = {word, sentBytes, timeoutMs, resolve, reject}
      restartTimer()
      settle()
    }),
  }
}

const LINE_LIMIT = 4096

const refusalOf = (text) => {
  const [reason, number] = text.split(' ')
  if (reason === 'full') return copyError(FULL_MESSAGE, 'full')
  if (reason === 'end' || reason === 'stall') return copyError('The copy was cut short.', 'cut')
  return copyError(`The copy program on the box stopped (${reason} ${number}).`, reason)
}

const createProgress = ({files, report}) => {
  const total = bytesOf(files)
  const starts = startsOf(files)
  const state = {bytes: 0, saidAt: 0}
  const say = ({file, bytes, isLast = false}) => {
    state.bytes = Math.max(state.bytes, bytes)
    if (!report || (!isLast && Date.now() - state.saidAt < PROGRESS_MS)) return
    state.saidAt = Date.now()
    report({kind: 'copy', file: file.path, number: files.indexOf(file) + 1, files: files.length,
      bytes: state.bytes, total})
  }
  return {
    streamed: ({file, bytes}) => say({file, bytes: starts[files.indexOf(file)] + bytes}),
    placed: (file) => {
      const bytes = starts[files.indexOf(file)] + file.data.length
      say({file, bytes, isLast: file === files.at(-1)})
    },
  }
}

const startsOf = (files) => {
  let at = 0
  return files.map(({data}) => {
    const start = at
    at += data.length
    return start
  })
}

const bytesOf = (files) => files.reduce((sum, {data}) => sum + data.length, 0)

const boxGone = (cause) => withAdvice(copyError('The box stopped answering during the copy.',
  cause.code, cause), 'Check that the box is on and its network cable is plugged in, then run ' +
  'install again.')

const copyError = (message, code, cause) => Object.assign(new Error(message, {cause}), {code})
