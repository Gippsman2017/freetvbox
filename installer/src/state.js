import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'

export const STATE_ROOT = process.env.FREETVBOX_HOME ||
  path.join(os.homedir(), '.config', 'freetvbox')

export const isMac = (value) => typeof value === 'string' &&
  /^[0-9a-f]{2}(:[0-9a-f]{2}){5}$/i.test(value)

export const boxDirectory = (mac) => {
  if (!isMac(mac)) throw new Error('The box gave no valid MAC address.')
  return path.join(STATE_ROOT, 'boxes', mac.replace(/:/g, '-'))
}

export const loadBoxState = async (mac) => {
  try {
    return JSON.parse(await fs.readFile(path.join(boxDirectory(mac), 'box.json'), 'utf8'))
  } catch (error) {
    if (error.code === 'ENOENT') return null
    throw error
  }
}

export const saveBoxState = async ({mac, state}) => {
  const directory = boxDirectory(mac)
  await fs.mkdir(directory, {recursive: true, mode: 0o700})
  const file = path.join(directory, 'box.json')
  await fs.writeFile(`${file}.tmp`, `${JSON.stringify({...state, saved: new Date().toISOString()},
    null, 2)}\n`, {mode: 0o600})
  await fs.rename(`${file}.tmp`, file)
  return file
}

export const saveBoxFile = async ({mac, name, data, mode = 0o600}) => {
  const directory = boxDirectory(mac)
  await fs.mkdir(directory, {recursive: true, mode: 0o700})
  const file = path.join(directory, name)
  await fs.writeFile(file, data, {mode})
  return file
}

export const knownBoxes = async () => {
  try {
    const entries = await fs.readdir(path.join(STATE_ROOT, 'boxes'))
    const macs = entries.map((entry) => entry.replace(/-/g, ':')).filter(isMac)
    const states = await Promise.all(macs.map(async (mac) => ({mac, state: await loadBoxState(mac)})))
    return states.filter(({state}) => state).map(({mac, state}) => ({...state, mac}))
  } catch (error) {
    if (error.code === 'ENOENT') return []
    throw error
  }
}
