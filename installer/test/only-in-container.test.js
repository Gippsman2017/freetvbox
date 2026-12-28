import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {fileURLToPath} from 'node:url'

const FOLDER = fileURLToPath(new URL('./containers', import.meta.url))
const GUARD = path.join(FOLDER, 'only-in-container.mjs')
const MESSAGE = /works only in its test container/

const files = fs.readdirSync(FOLDER, {recursive: true}).map((name) => path.join(FOLDER, name))
const named = (ending) => files.filter((file) => file.endsWith(ending) && file !== GUARD)
const linesOf = (file) => fs.readFileSync(file, 'utf8').split('\n')
const relative = (file) => path.relative(FOLDER, file)
const runners = named('/run.sh')
const shellScripts = named('.sh').filter((file) => !runners.includes(file))

const runWith = (command, args, env = {}) => spawnSync(command, args, {encoding: 'utf8', env})

test('each container script loads the guard before anything else', () => {
  assert.ok(named('.mjs').length > 8)
  for (const file of named('.mjs')) {
    const target = /^import '(\.[^']+)'$/.exec(linesOf(file)[0])?.[1]
    assert.equal(target && path.resolve(path.dirname(file), target), GUARD, relative(file))
  }
})

test('the guard stops a script outside its container, and lets it go on inside', () => {
  const outside = runWith(process.execPath, [GUARD])
  assert.equal(outside.status, 1)
  assert.match(outside.stderr, MESSAGE)
  assert.equal(runWith(process.execPath, [GUARD], {FREETVBOX_TEST_CONTAINER: '1'}).status, 0)
})

test('each shell script starts with the same guard', () => {
  assert.ok(shellScripts.length)
  for (const file of shellScripts) {
    const guard = linesOf(file)[1]
    assert.match(guard, /^\[ "\$\{FREETVBOX_TEST_CONTAINER:-\}" = 1 \] \|\| \{ .*exit 1; \}$/, relative(file))
    const outside = runWith('/bin/sh', ['-c', guard])
    assert.equal(outside.status, 1, relative(file))
    assert.match(outside.stderr, MESSAGE)
    assert.equal(runWith('/bin/sh', ['-c', guard], {FREETVBOX_TEST_CONTAINER: '1'}).status, 0)
  }
})

test('only run.sh sets the variable, on the container that it starts', () => {
  for (const file of runners) {
    assert.match(fs.readFileSync(file, 'utf8'),
      /docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 /, relative(file))
  }
})
