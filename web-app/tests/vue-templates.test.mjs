import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync} from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {VUE_RUNTIME, compiledModule} from '../tools/compile-templates.mjs'

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), '../web')

const scriptsIn = (folder) => readdirSync(folder, {withFileTypes: true}).flatMap((entry) => {
  const place = path.join(folder, entry.name)
  if (entry.isDirectory()) return entry.name === 'vendor' ? [] : scriptsIn(place)
  return entry.name.endsWith('.js') ? [place] : []
})

const withTemplates = scriptsIn(web).filter((file) => readFileSync(file, 'utf8')
  .includes('template: `'))

test('every Vue template compiles to a render function with no template left', () => {
  assert.ok(withTemplates.length > 0)
  for (const file of withTemplates) {
    const output = compiledModule(readFileSync(file, 'utf8'), file)
    assert.doesNotMatch(output, /template:\s*`/, file)
    assert.match(output, /render: render_1\b/, file)
    assert.match(output, new RegExp(`from '${VUE_RUNTIME}'`), file)
  }
})

test('every compiled module is valid JavaScript', () => {
  const work = mkdtempSync(path.join(os.tmpdir(), 'vue-templates-'))
  try {
    for (const file of withTemplates) {
      const output = path.join(work, `${path.basename(file, '.js')}.mjs`)
      writeFileSync(output, compiledModule(readFileSync(file, 'utf8'), file))
      execFileSync(process.execPath, ['--check', output])
    }
  } finally {
    rmSync(work, {recursive: true, force: true})
  }
})

test('the web app loads only the runtime build of Vue', () => {
  const full = scriptsIn(web).filter((file) => readFileSync(file, 'utf8')
    .includes('vue.esm-browser'))
  assert.deepEqual(full, [])
})

test('a template with a substitution is refused', () => {
  const source = 'const A = {template: `<p>${"x"}</p>`}'
  assert.throws(() => compiledModule(source, 'a.js'), /substitution/)
})
