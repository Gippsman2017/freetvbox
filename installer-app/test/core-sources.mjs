import fs from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const appSource = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'src')
const coreSource = path.join(appSource, '..', '..', 'installer', 'src')
const IMPORT = /(?:from|import)\s*\(?\s*'(\.[^']+\.js)'/g

export const coreSourcesInApp = () => {
  const reached = new Set()
  const follow = (file) => {
    if (reached.has(file)) return
    reached.add(file)
    for (const [, target] of fs.readFileSync(file, 'utf8').matchAll(IMPORT)) {
      follow(path.resolve(path.dirname(file), target))
    }
  }
  follow(path.join(appSource, 'main.js'))
  return [...reached].filter((file) => path.dirname(file) === path.resolve(coreSource)).sort()
}
