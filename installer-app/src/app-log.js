import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

const MAX_LOG_BYTES = 512 * 1024

export const createAppLog = ({folder, maxBytes = MAX_LOG_BYTES, person = thisPerson()}) => {
  const filePath = path.join(folder, 'main.log')
  const previousPath = path.join(folder, 'main.old.log')

  const write = (message) => {
    try {
      fs.mkdirSync(folder, {recursive: true})
      if (sizeOf(filePath) > maxBytes) fs.renameSync(filePath, previousPath)
      fs.appendFileSync(filePath,
        `${new Date().toISOString()} [${process.pid}] ${redact({text: message, person})}\n`)
    } catch {
      return false
    }
    return true
  }

  return {folder, filePath, write}
}

export const redact = ({text, person: {home, name}}) => hideName({name,
  text: PRIVATE_PATTERNS.reduce((safe, [pattern, shown]) => safe.replace(pattern, shown),
    hideHome({home, text: String(text)}))})

export const describeError = (error) => {
  if (!(error instanceof Error)) return 'a value that is not an error'
  const frames = String(error.stack ?? '').split('\n').filter((line) => /^\s+at /.test(line))
  return [[error.name, error.code].filter(Boolean).join(' '), ...frames].join('\n')
}

const PRIVATE_PATTERNS = [
  [/(?:[A-Za-z]:)?[\\/]+(?:Users|home)[\\/]+[^\\/\n"'<>|():]+/gi, '~'],
  [/(?<![0-9a-f])(?:[0-9a-f]{2}[:-]){5}[0-9a-f]{2}(?![0-9a-f])/gi, '<mac>'],
  [/(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?![\d.])/g, '<address>'],
  [/(?<![0-9a-z:])(?:fe80|f[cd][0-9a-f]{2}|2[0-9a-f]{3}):[0-9a-f:]*[0-9a-f](?:%\w+)?/gi, '<address>']
]

const hideHome = ({text, home}) =>
  homeSpellings(home).reduce((safe, spelling) => safe.replaceAll(spelling, '~'), text)

const hideName = ({text, name}) => (name ? text.replace(wholeWord(name), '<user>') : text)

const homeSpellings = (home) => {
  if (!home || home === '/') return []
  const slashed = home.replaceAll('\\', '/')
  return [home, slashed, encodeURI(slashed)]
}

const wholeWord = (name) =>
  new RegExp(`(?<![\\p{L}\\p{N}])${name.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}(?![\\p{L}\\p{N}])`, 'giu')

const thisPerson = () => ({home: os.homedir(), name: userName()})

const userName = () => {
  try {
    return os.userInfo().username
  } catch {
    return ''
  }
}

const sizeOf = (filePath) => {
  try {
    return fs.statSync(filePath).size
  } catch {
    return 0
  }
}
