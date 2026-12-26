import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, freePort, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const TOO_MANY = 'Too many programmes match. Try a longer name.'
const LOADING = 'The guide is still updating. Try again soon.'
const children = []
const folders = []

after(() => {
  for (const child of children) child.kill()
  for (const folder of folders) fs.rmSync(folder, {recursive: true, force: true})
})

const startRecorder = async (env) => {
  const mock = await startMock({env, readyMs: 10000})
  children.push(mock.child)
  return {recorderPort: mock.tvheadendPort, daemonPort: mock.freetvboxdPort}
}

const silentRecorder = async () => ({recorderPort: await freePort(), daemonPort: await freePort()})

const boxWith = async (env, {recorder = true} = {}) => {
  const {recorderPort, daemonPort} = recorder
    ? await startRecorder(env)
    : await silentRecorder()
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-words-'))
  folders.push(folder)
  const data = path.join(folder, 'data')
  const recorderUrl = `http://127.0.0.1:${recorderPort}`
  const binary = await buildWebApp()
  const token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 10000, args: ['--data', data, '--disk', folder,
    '--recordings-root', folder, '--tvheadend-port', String(recorderPort),
    '--freetvboxd-port', String(daemonPort)]})
  children.push(web.child)
  const base = `http://127.0.0.1:${web.port}`
  const call = async (method, route, body) => {
    const response = await fetch(`${base}/api/v1/${route}`, {method,
      headers: {'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1'},
      ...(body && {body: JSON.stringify(body)})})
    return {status: response.status, ...await response.json()}
  }
  const rules = async () =>
    (await (await fetch(`${recorderUrl}/api/dvr/autorec/grid`)).json()).entries
  return {
    preview: (words) => call('GET', `watchlist/preview?words=${encodeURIComponent(words)}`),
    add: (words, descriptions) => call('POST', 'watchlist', {words, descriptions}),
    scheduled: () => call('GET', 'scheduled'),
    call,
    ruleNames: async () => (await rules()).map(({name}) => name),
    rules,
  }
}

const box = await boxWith({MOCK_WORDS: 'on'})

test('the preview counts whole words in titles and descriptions', async () => {
  const comet = await box.preview('  comet ')
  assert.deepEqual([comet.words, comet.titles, comet.descriptions], ['comet', 3, 101])
  assert.equal(comet.limit, 100)
  assert.equal(comet.programmes.filter((programme) => programme.in_title).length, 3)
  assert.equal((await box.preview('come')).descriptions, 0)
})

test('the preview stops at 7 days and lists 200 programmes by start time', async () => {
  const {programmes, descriptions} = await box.preview('series')
  const limit = Date.now() / 1000 + 7 * 24 * 60 * 60
  assert.ok(descriptions > 200)
  assert.equal(programmes.length, 200)
  assert.ok(programmes.every(({start: begins}) => begins < limit))
  const starts = programmes.map(({start: begins}) => begins)
  assert.deepEqual(starts, starts.toSorted((a, b) => a - b))
})

test('one letter is refused', async () => {
  assert.equal((await box.preview('x')).status, 400)
  assert.equal((await box.add('x', false)).status, 400)
})

test('exactly 100 matches are added with the scope in the name', async () => {
  assert.equal((await box.preview('Regatta')).titles, 100)
  assert.equal((await box.add('Regatta', true)).status, 200)
  const rule = (await box.scheduled()).series.find(({title}) => title === 'Mentions “Regatta”')
  assert.equal(rule.watch, true)
  assert.equal(rule.words, true)
  assert.ok(rule.upcoming > 0)
  const again = await box.add('regatta', true)
  assert.deepEqual([again.status, again.error], [409, 'Already on the Watchlist'])
  const saved = (await box.rules()).find(({name}) => name === 'Mentions “Regatta”')
  assert.equal(saved.title, '\\bRegatta\\b')
  assert.equal(saved.fulltext, true)
  assert.equal(saved.comment, 'freetvbox watch words')
})

test('101 matches are refused and no rule is made', async () => {
  assert.equal((await box.preview('Lantern')).titles, 101)
  const refused = await box.add('Lantern', false)
  assert.deepEqual([refused.status, refused.error], [422, TOO_MANY])
  assert.ok(!(await box.ruleNames()).some((name) => name.includes('Lantern')))
})

test('titles are added when titles and descriptions are over the limit', async () => {
  const refused = await box.add('Comet', true)
  assert.deepEqual([refused.status, refused.error], [422, TOO_MANY])
  assert.equal((await box.add('Comet', false)).status, 200)
  const names = await box.ruleNames()
  assert.ok(names.includes('Title has “Comet”') && !names.includes('Mentions “Comet”'))
})

test('an add switches a paused rule on again under the limit', async () => {
  const {uuid} = (await box.rules()).find(({name}) => name === 'Mentions “Regatta”')
  assert.equal((await box.call('POST', `series/${uuid}/pause`)).status, 200)
  assert.equal((await box.add('Regatta', true)).status, 200)
  const rule = (await box.rules()).find((item) => item.uuid === uuid)
  assert.equal(rule.enabled, true)
})

test('a word that is not in a full guide is added', async () => {
  assert.equal((await box.preview('Zeppelin')).descriptions, 0)
  assert.equal((await box.add('Zeppelin', true)).status, 200)
})

test('an empty or loading guide refuses the preview and the add', async () => {
  for (const guide of ['none', 'loading']) {
    const waiting = await boxWith({MOCK_GUIDE: guide, MOCK_RECORDING: 'none'})
    const preview = await waiting.preview('Regatta')
    const added = await waiting.add('Regatta', false)
    assert.deepEqual([preview.status, preview.error], [503, LOADING], guide)
    assert.deepEqual([added.status, added.error], [503, LOADING], guide)
    assert.ok(!(await waiting.ruleNames()).some((name) => name.includes('Regatta')))
  }
})

test('no answer from the recorder refuses the preview and the add', async () => {
  const silent = await boxWith({}, {recorder: false})
  assert.equal((await silent.preview('Regatta')).status, 502)
  assert.ok((await silent.add('Regatta', false)).status >= 502)
})

test('the web app uses the limit and the message of the box', () => {
  const header = fs.readFileSync(path.join(repo, 'freetvboxd/watch_words.h'), 'utf8')
  const guide = fs.readFileSync(path.join(repo, 'web-app/web/guide.js'), 'utf8')
  const [, limit] = /WATCH_WORDS_MATCH_LIMIT (\d+)/.exec(header)
  const [, message] = /WATCH_WORDS_OVER_LIMIT_TEXT "([^"]+)"/.exec(header)
  assert.ok(guide.includes(`WATCH_MATCH_LIMIT = ${limit}\n`))
  assert.ok(guide.includes(`TOO_MANY_MATCHES = '${message}'`))
})
