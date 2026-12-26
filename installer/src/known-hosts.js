import crypto from 'node:crypto'
import fs from 'node:fs'

export const hostKeyTypes = ({file, host, port}) =>
  [...new Set(savedKeys({file, host, port}).map(({type}) => type))]

export const acceptHostKey = ({file, host, port, key}) => {
  const saved = savedKeys({file, host, port})
  if (saved.length) return saved.some((entry) => entry.key.equals(key))
  rememberHostKey({file, host, port, key})
  return true
}

const savedKeys = ({file, host, port}) => {
  const name = hostName({host, port})
  return readLines(file).map(parseLine).filter(({hosts}) => hosts.some((entry) =>
    entry.startsWith('|1|') ? isHashOf({entry, name}) : entry === name))
}

const readLines = (file) => {
  try {
    return fs.readFileSync(file, 'utf8').split(/\r?\n/)
      .filter((line) => line.trim() && !line.trim().startsWith('#'))
  } catch (error) {
    if (error.code === 'ENOENT') return []
    throw error
  }
}

const parseLine = (line) => {
  const [hosts, type, encoded] = line.trim().split(/\s+/)
  const key = Buffer.from(encoded || '', 'base64')
  if (hosts.startsWith('@') || /[*?!]/.test(hosts) || !type || keyType(key) !== type) {
    throw new Error('The file of saved SSH host keys has a line that cannot be read.')
  }
  return {hosts: hosts.split(','), type, key}
}

const keyType = (key) => key.length > 4
  ? key.subarray(4, 4 + key.readUInt32BE(0)).toString('latin1')
  : null

const isHashOf = ({entry, name}) => {
  const [, , salt, hash] = entry.split('|')
  return crypto.createHmac('sha1', Buffer.from(salt, 'base64')).update(name)
    .digest('base64') === hash
}

const rememberHostKey = ({file, host, port, key}) => {
  const line = `${hostName({host, port})} ${keyType(key)} ${key.toString('base64')}\n`
  fs.appendFileSync(file, line, {mode: 0o600})
}

const hostName = ({host, port}) => port === 22 ? host : `[${host}]:${port}`
