import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync, spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

const SOURCES = ['web-app/tests/mcp_rules_test.c', 'web-app/mcp_text.c', 'web-app/mcp_time.c',
  'web-app/mcp_limits.c', 'web-app/http.c', 'freetvboxd/cjson/cJSON.c']
const FLAGS = ['-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-O1',
  '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined']

test('times, limits, texts and a fuzz run hold with the sanitizers on', () => {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-mcp-rules-'))
  const binary = path.join(work, 'mcp_rules_test')
  execFileSync('cc', [...FLAGS, '-o', binary, ...SOURCES, '-lm', '-lpthread'], {stdio: 'pipe'})
  const {status, stdout, stderr} = spawnSync(binary, {encoding: 'utf8'})
  fs.rmSync(work, {recursive: true, force: true})
  assert.equal(status, 0, `${stdout}${stderr}`.slice(0, 4000))
})
