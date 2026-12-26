import crypto from 'node:crypto'

const ESCAPE = 0x7d

export const fakeBox = ({faults = [], piece = 4096, delayMs = 0,
  controlFault = null} = {}) => {
  const box = {files: {}, uploads: [], commands: [], streams: 0, live: 0, raw: []}
  const shell = {
    run: async (command) => {
      box.commands.push(command)
      return (box.streams && controlFault?.()) || {code: 0, output: ''}
    },
    upload: async ({data, path, mode, onBytes}) => {
      box.uploads.push(path)
      for (let at = 0; at < data.length; at += piece) onBytes?.(Math.min(at + piece, data.length))
      box.files[path] = {data: Buffer.from(data), mode}
    },
    openStream: async () => {
      const fault = faults[box.streams++] ?? {}
      if (fault.noStream) throw Object.assign(new Error('refused'), {code: 'connect'})
      return receiverStream({box, fault, delayMs})
    },
  }
  return {box, shell}
}

const receiverStream = ({box, fault, delayMs}) => {
  const state = {listener: () => {}, closing: [], closed: false, held: Buffer.alloc(0), file: null,
    escaped: false, total: 0, placed: 0}
  box.live++
  const say = (text, waitMs = 0) =>
    setTimeout(() => state.closed || state.listener(Buffer.from(text)), waitMs)
  const close = () => {
    if (state.closed) return
    state.closed = true
    box.live--
    state.closing.forEach((action) => action())
  }
  const refuse = (reason) => {
    state.refused = true
    say(`NO ${reason} 0\n`)
    setTimeout(close, 5)
  }
  const breakOff = () => {
    state.refused = true
    setTimeout(close, 5)
  }
  const decode = (data) => {
    const out = []
    for (const byte of data) {
      if (state.escaped) out.push(byte ^ 0x20)
      else if (byte !== ESCAPE) out.push(byte)
      state.escaped = !state.escaped && byte === ESCAPE
    }
    return Buffer.from(out)
  }
  const place = () => {
    const {file} = state
    state.file = null
    const sum = crypto.createHash('sha256').update(file.data).digest('hex')
    if (sum !== file.sum) return refuse('sum')
    box.files[file.path] = {data: file.data, mode: file.mode}
    say(`AT ${state.total}\n`)
    say(`OK ${++state.placed}\n`, fault.syncMs)
  }
  const take = () => {
    while (!state.closed && !state.refused) {
      if (!state.file) {
        const at = state.held.indexOf('\n')
        if (at < 0) return
        const line = state.held.subarray(0, at).toString()
        state.held = state.held.subarray(at + 1)
        if (line === 'END') return close()
        const [mode, bytes, sum, path] = line.split(' ')
        state.file = {mode, bytes: Number(bytes), sum, path, data: Buffer.alloc(0)}
        if (fault.fullAt === path) return refuse('full')
      }
      const {file} = state
      const part = state.held.subarray(0, file.bytes - file.data.length)
      state.held = state.held.subarray(part.length)
      state.total += part.length
      file.data = Buffer.concat([file.data, part])
      if (part.length) say(`AT ${state.total}\n`)
      if (fault.cutAt && state.total >= fault.cutAt) return breakOff()
      if (file.data.length < file.bytes) return
      place()
    }
  }
  if (!fault.isMute) say('Last login: today\r\nREADY 71\r\n')
  return {
    onData: (listener) => { state.listener = listener },
    onClose: (action) => state.closed ? action() : state.closing.push(action),
    write: async (data) => {
      if (delayMs) await new Promise((resolve) => setTimeout(resolve, delayMs))
      if (state.closed) throw new Error('closed')
      box.raw.push(Buffer.from(data))
      if (fault.goesSilentAt && state.total >= fault.goesSilentAt) return
      const bytes = decode(data)
      if (fault.damages && bytes.length > 1000) bytes[500] ^= 1
      state.held = Buffer.concat([state.held, bytes])
      take()
    },
    end: () => {},
    cut: close,
  }
}
