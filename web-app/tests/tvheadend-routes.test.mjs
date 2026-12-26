import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readdirSync, readFileSync} from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const repo = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..')
const SHIPPED_DIRS = ['freetvboxd', 'web-app', 'installer', 'installer-app', 'boot-hook', 'tools',
  'ui', 'alpine', 'scripts']
const SOURCE_FILE = /\.(c|h|js|mjs|cjs|sh|ps1)$/
const SKIPPED_DIRS = new Set(['node_modules', 'build', 'dist', 'vendor', 'third-party', 'tests',
  'test'])
const CRASHING_ROUTES = ['cancel', 'remove'].map((action) => ['dvr', 'entry', action].join('/'))

const sourceFiles = (dir) => readdirSync(dir, {withFileTypes: true}).flatMap((entry) => {
  const full = path.join(dir, entry.name)
  if (entry.isDirectory()) return SKIPPED_DIRS.has(entry.name) ? [] : sourceFiles(full)
  return SOURCE_FILE.test(entry.name) ? [full] : []
})

const shippedFiles = () => SHIPPED_DIRS.flatMap((dir) => sourceFiles(path.join(repo, dir)))

test('no shipped source calls a TVHeadend route that crashes it', () => {
  const callers = shippedFiles()
    .filter((file) => CRASHING_ROUTES.some((route) => readFileSync(file, 'utf8').includes(route)))
    .map((file) => path.relative(repo, file))
  assert.deepEqual(callers, [])
})

test('only the guarded loader reads a guide event by its id', () => {
  const callers = shippedFiles()
    .filter((file) => file.endsWith('.c') && readFileSync(file, 'utf8').includes('events/load'))
    .map((file) => path.relative(repo, file))
  assert.deepEqual(callers, [path.join('freetvboxd', 'guide_event.c')])
})

test('the scan reads the files that talk to TVHeadend', () => {
  const scanned = shippedFiles().map((file) => path.relative(repo, file))
  assert.ok(scanned.includes(path.join('web-app', 'guide_api.c')))
  assert.ok(scanned.includes(path.join('freetvboxd', 'schedule.c')))
})
