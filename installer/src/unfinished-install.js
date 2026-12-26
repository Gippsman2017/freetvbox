import fs from 'node:fs/promises'
import path from 'node:path'
import {boxDirectory, isMac, saveBoxFile} from './state.js'

export const UNFINISHED_FILE = 'unfinished-install.json'

export const noteUnfinishedInstall = async ({mac, action, answers = {}, backupFile = null}) => {
  if (!isMac(mac)) return
  await saveBoxFile({mac, name: UNFINISHED_FILE,
    data: `${JSON.stringify({action, answers, backupFile}, null, 2)}\n`})
}

export const unfinishedInstall = async (mac) => {
  if (!isMac(mac)) return null
  const note = await fs.readFile(fileOf(mac), 'utf8').then(JSON.parse).catch(() => null)
  if (!ACTIONS.includes(note?.action)) return null
  const isObject = note.answers && typeof note.answers === 'object'
  return {action: note.action, answers: isObject ? note.answers : {},
    backupFile: typeof note.backupFile === 'string' ? note.backupFile : null}
}

export const forgetUnfinishedInstall = async (mac) => {
  if (isMac(mac)) await fs.rm(fileOf(mac), {force: true}).catch(() => {})
}

const ACTIONS = ['install', 'update', 'repair']

const fileOf = (mac) => path.join(boxDirectory(mac), UNFINISHED_FILE)
