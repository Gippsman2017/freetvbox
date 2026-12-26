import fs from 'node:fs/promises'
import path from 'node:path'
import {STATE_ROOT} from './state.js'
import {addressOnComputer, isSecondAddress, LONGEST_SECONDS, waitUntil} from './reach-helper.js'

export const createNote = ({file = path.join(STATE_ROOT, 'second-address.json'),
  hasAddress = addressOnComputer, isRunning = processRuns, now = Date.now,
  helperWaitMs = 3000} = {}) => {
  const forget = () => fs.rm(file, {force: true}).catch(() => {})

  const write = async ({card, address}) => {
    await fs.mkdir(path.dirname(file), {recursive: true, mode: 0o700})
    const note = {card: String(card), address, added: new Date(now()).toISOString(), installer: process.pid}
    await fs.writeFile(file, `${JSON.stringify(note, null, 2)}\n`, {mode: 0o600})
  }

  const read = async () => {
    const note = await fs.readFile(file, 'utf8').then(JSON.parse).catch(() => null)
    if (!isSecondAddress(note?.address) || ![note.card, note.added].every(isText)) {
      await forget()
      return null
    }
    const isYoung = now() - Date.parse(note.added) < LONGEST_SECONDS * 1000
    const isBusy = isYoung && note.installer !== process.pid && isRunning(note.installer)
    const {card, address} = note
    if (isBusy) return hasAddress(address) ? {card, address, isBusy} : null
    const isGone = await waitUntil({check: () => !hasAddress(address), timeoutMs: helperWaitMs})
    if (!isGone) return {card, address, isBusy}
    await forget()
    return null
  }

  const current = () => read().catch(() => null)

  const leftover = async () => {
    const note = await current()
    return note && !note.isBusy ? note.address : null
  }

  const keep = async (old) => {
    if (old && hasAddress(old.address)) await write(old).catch(() => {})
  }

  return {write: (values) => write(values).catch(() => {}), forget, keep, current, leftover}
}

const isText = (value) => typeof value === 'string'

const processRuns = (pid) => {
  try {
    return Number.isInteger(pid) && pid > 0 && process.kill(pid, 0)
  } catch (error) {
    return error.code === 'EPERM'
  }
}
