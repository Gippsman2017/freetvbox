import fs from 'node:fs/promises'
import path from 'node:path'
import ssh2 from '../vendor/ssh2/ssh2.cjs'
import {boxDirectory} from './state.js'
import {withAdvice} from './ui.js'

export const ensureSshKey = async ({mac, directory = boxDirectory(mac)}) => {
  const keyFile = path.join(directory, 'id_ed25519')
  if (await exists(keyFile)) return keyFile
  const pair = ssh2.utils.generateKeyPairSync('ed25519', {comment: `freetvbox-${mac}`})
  try {
    await fs.mkdir(directory, {recursive: true, mode: 0o700})
    await fs.writeFile(`${keyFile}.pub`, `${pair.public}\n`)
    await fs.writeFile(`${keyFile}.new`, `${pair.private.trimEnd()}\n`, {mode: 0o600})
    await fs.rename(`${keyFile}.new`, keyFile)
  } catch (error) {
    throw withAdvice(new Error(`This computer could not save its SSH key (${error.code}).`),
      `Check that you can write to ${directory} and that the disk is not full, then run ` +
      'this command again.')
  }
  return keyFile
}

const exists = (file) => fs.access(file).then(() => true, () => false)
