import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import {REPO} from './uninstall-fixtures.js'

const BUILD_ONLY = /^(build|embed|fetch)/
const filesIn = (folder, ending) => fs.readdirSync(path.join(REPO, folder))
  .filter((name) => name.endsWith(ending) && !BUILD_ONLY.test(name))
  .map((name) => path.join(folder, name))

const BOX_FILES = [...filesIn('boot-hook', '.sh'), ...filesIn('freetvboxd', '.sh'),
  ...filesIn('alpine', '.sh'), ...filesIn('installer/src', '.js'), ...filesIn('freetvboxd', '.c'),
  ...filesIn('web-app', '.c')]

const brokenGreps = (text) => [...text.matchAll(/\b([ef]?)grep((?:\s+--?[\w-]+)+)/g)]
  .filter(([, kind, words]) => {
    const flags = words.split(/\s+/).filter((word) => /^-[A-Za-z]/.test(word)).join('')
    const long = /--line-regexp/.test(words)
    return long || (/x/.test(flags) && !flags.includes('F') && kind !== 'f')
  })
  .map(([command]) => command)

test('the search for broken greps finds each form and leaves the working ones', () => {
  for (const text of ['grep -qx "$1" file', 'grep -qxE "a|b"', 'grep -q -x a', 'egrep -x a',
    'grep --line-regexp a']) {
    assert.equal(brokenGreps(text).length, 1, text)
  }
  for (const text of ['grep -Fqx a', 'grep -qxF -- a', 'grep -q -F -x a', 'fgrep -x a',
    'grep -w a', 'grep -vE "x"', 'grep -o "a x"', 'grep " -x "']) {
    assert.deepEqual(brokenGreps(text), [], text)
  }
})

test('no script or command for the box uses grep -x without -F, which never matches in BusyBox 1.21.1', () => {
  assert.ok(BOX_FILES.includes('boot-hook/uninstall.sh'))
  assert.ok(BOX_FILES.includes('installer/src/follow-uninstall.js'))
  const found = BOX_FILES.flatMap((file) =>
    brokenGreps(fs.readFileSync(path.join(REPO, file), 'utf8')).map((command) => `${file}: ${command}`))
  assert.deepEqual(found, [])
})
