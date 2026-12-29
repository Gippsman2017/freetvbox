import fs from 'node:fs'
import path from 'node:path'
import {STATE_ROOT, isMac} from './state.js'

export const LOGIN_FILES = ['id_ed25519', 'id_ed25519.pub', 'known_hosts', 'ssh-port', 'box.json',
  'unfinished-install.json']

export const rememberLogins = ({root = STATE_ROOT} = {}) => {
  const boxes = path.join(root, 'boxes')
  const folders = [path.dirname(root), root, boxes]
  const missingFolders = folders.filter((folder) => !fs.existsSync(folder))
  const existing = new Set(namesIn(boxes).filter((name) =>
    fs.existsSync(path.join(boxes, name, 'id_ed25519')) ||
    fs.existsSync(path.join(boxes, name, 'box.json'))))
  const foldersBefore = new Set(namesIn(boxes))
  const isNew = (mac) => isMac(mac) && !existing.has(folderName(mac))
  return {
    isNew,
    deleteNew: (mac) => {
      if (!isNew(mac)) return
      const folder = path.join(boxes, folderName(mac))
      for (const file of LOGIN_FILES) fs.rmSync(path.join(folder, file), {force: true})
      if (!foldersBefore.has(folderName(mac))) removeIfEmpty(folder)
      missingFolders.toReversed().forEach(removeIfEmpty)
    },
  }
}

const folderName = (mac) => mac.replace(/:/g, '-')

const namesIn = (folder) => {
  try {
    return fs.readdirSync(folder)
  } catch {
    return []
  }
}

const removeIfEmpty = (folder) => {
  try {
    fs.rmdirSync(folder)
  } catch {
    return
  }
}
