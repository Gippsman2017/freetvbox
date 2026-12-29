import {test} from 'node:test'
import assert from 'node:assert/strict'
import {askSources, typedPath} from '../src/ask-sources.js'
import {answersFor, answersOf, choicesOfLastTime, firstSource, sourceNote, sourceRows} from '../src/source-choice.js'
import {renderedWords} from './source-words.js'

const lastInstall = {recordings: 12, savedOn: '21 December 2026, 9:40 pm', savedAt: 200e3,
  isOnComputer: false, hasSettings: true, isRest: false}
const fetch = {recordings: 32, series: 14, favourites: 19, hasSettings: true, hasParentalLock: true}
const none = {lastInstall: null, fetch: null, file: null}
const all = {...none, lastInstall, fetch}
const backup = {name: 'a.json', backup: {saved_at: 100}}

const terminal = ({yes = false, no = [], picks = [], typed = []} = {}) => {
  const asked = []
  const said = []
  const say = (text) => said.push(text)
  return {asked, said, title: say, info: say, warn: say, interactive: () => !yes,
    confirm: async (question, key, {isYes}) => {
      asked.push(question)
      return isYes && !no.includes(key)
    },
    choose: async (_question, options, first) => {
      asked.push(options)
      return yes || !picks.length ? first : picks.shift()
    },
    ask: async (question) => {
      asked.push(question)
      return typed.shift() ?? ''
    }}
}

test('--yes takes the last install when there is one, else Fetch, with all recordings', async () => {
  const chosen = async (sources) => (await askSources({ui: terminal({yes: true}), sources})).answers
  assert.deepEqual(await chosen(all),
    {source: 'last-install', 'restore-recordings': true, 'import-recordings': true})
  assert.deepEqual(await chosen({...all, lastInstall: null}), {source: 'fetch',
    'import-recordings': true, 'import-series': true, 'import-favourites': true,
    'import-settings': true, 'import-parental': true})
  assert.deepEqual(await chosen(none), {source: 'fresh'})
})

test('a box whose first bring-in is done keeps its settings, also with --yes', async () => {
  const sources = {...all, isInstalled: true}
  const chosen = async (more, yes) =>
    (await askSources({ui: terminal({yes}), sources: {...sources, ...more}})).answers.source
  for (const yes of [true, false]) {
    assert.equal(await chosen({isSettled: true}, yes), 'fresh')
    assert.equal(await chosen({}, yes), 'last-install')
  }
  assert.equal(firstSource({...sources, isInstalled: false, isSettled: true}), 'last-install')
})

test('each earlier install with settings is one more source, and the page and the terminal agree', async () => {
  const earlier = [{id: '20261102091500', savedOn: '2 November 2026, 8:15 pm', isOnComputer: false,
    isRest: false, hasSettings: true}]
  const sources = {...all, lastInstall: {...lastInstall, earlier}}
  const ui = terminal({picks: [1]})
  const {answers} = await askSources({ui, sources})
  assert.equal(answers.source, 'earlier-20261102091500')
  assert.deepEqual(answersOf(answers), answers)
  assert.deepEqual(sourceRows(sources).map(({title}) => title),
    ['Your last install', 'An earlier install', 'A backup file', 'Start fresh', 'Fetch'])
  assert.ok(renderedWords({sources}).includes('as they were on 2 November 2026, 8:15 pm.'))
  assert.match(ui.said.at(-1), /set it again on the TV/)
})

test('--backup chooses the file, and only the recordings are asked', async () => {
  for (const yes of [true, false]) {
    const ui = terminal({yes, no: yes ? [] : ['import-recordings']})
    const result = await askSources({ui, sources: all, backup})
    assert.deepEqual(result.answers, {source: 'file', 'restore-recordings': true,
      'import-recordings': yes})
    assert.equal(result.backup, backup)
    assert.deepEqual(ui.asked, ['12 Freetvbox recordings?', '32 Fetch recordings?'])
    assert.match(ui.said.join('\n'), /Changes you made after .* aren’t in this file\./)
  }
})

test('the questions stand in the order of the page: recordings, source, then the Fetch settings', async () => {
  const ui = terminal({picks: [3], no: ['import-parental']})
  const {answers} = await askSources({ui, sources: all})
  assert.deepEqual(ui.asked.map((question) => Array.isArray(question)
    ? question.map((option) => option.split('.')[0]) : question), ['12 Freetvbox recordings?',
    '32 Fetch recordings?', ['Your last install', 'A backup file', 'Start fresh', 'Fetch'],
    '14 series recordings?', '19 favourite channels?', 'Subtitle and picture settings?',
    'Parental lock?'])
  assert.equal(answers.source, 'fetch')
  assert.equal(answers['import-parental'], false)
  assert.match(ui.said.at(-1), /set it again on the TV/)
})

test('later, the settings on the box stay unless another source is chosen', async () => {
  const sources = {...all, isLater: true, isInstalled: true, fetch: {...fetch, ownFavourites: 5}}
  assert.deepEqual((await askSources({ui: terminal({yes: true}), sources})).answers,
    {source: 'fresh', 'restore-recordings': true, 'import-recordings': true})
  const ui = terminal()
  await askSources({ui, sources: {...sources, lastInstall: null, fetch: {recordings: 2}}})
  assert.deepEqual(ui.asked, ['2 Fetch recordings?'])
})

test('a wrong path for the backup file asks for the source again', async () => {
  const ui = terminal({picks: [1, 1, 1], typed: ['wrong.json', '', '"/tmp/a b.json"']})
  const paths = []
  const result = await askSources({ui, sources: all, readFile: async (file) => {
    paths.push(file)
    if (file === 'wrong.json') throw Object.assign(new Error('no'), {code: 'ENOENT'})
    return backup
  }})
  assert.deepEqual(paths, ['wrong.json', '/tmp/a b.json'])
  assert.equal(result.answers.source, 'file')
  assert.equal(result.backup, backup)
  assert.ok(ui.said.includes('There’s no file at that path.'))
})

test('a first install takes a typed backup file in place of the Fetch settings', async () => {
  const ui = terminal({typed: ['a.json']})
  const result = await askSources({ui, sources: {...none, fetch}, readFile: async () => backup})
  assert.deepEqual(result.answers, {source: 'file', 'import-recordings': true})
})

test('a path dragged into the terminal loses its quotes and backslashes', () => {
  const mac = {home: '/Users/sam', platform: 'darwin'}
  assert.equal(typedPath('/tmp/my\\ file.json ', mac), '/tmp/my file.json')
  assert.equal(typedPath('~/a.json', mac), '/Users/sam/a.json')
  assert.equal(typedPath('C:\\Temp\\a.json', {platform: 'win32'}), 'C:\\Temp\\a.json')
})

test('the terminal and the page have the same rows in the same words', async () => {
  const ui = terminal()
  await askSources({ui, sources: all})
  const page = renderedWords({sources: all})
  for (const {title, detail} of sourceRows(all)) {
    assert.ok(page.includes(title) && page.includes(detail), title)
    assert.ok(ui.asked.at(-1).includes(`${title}. ${detail}`), title)
  }
})

test('settings kept only on this computer say so, also when they are not used', () => {
  const sources = {...all, lastInstall: {...lastInstall, recordings: 0, isOnComputer: true}}
  assert.match(sourceRows(sources)[0].detail, /They’re on this computer\.$/)
  assert.equal(sourceNote({sources, source: 'fresh'}).lines[0], 'Your old Fetch settings stay on ' +
    'the hard drive, and your old Freetvbox settings stay on this computer, but Freetvbox won’t use them.')
  assert.deepEqual(answersFor({sources, source: 'last-install'}),
    {source: 'last-install', 'import-recordings': true})
})

test('a box with Freetvbox on it keeps its settings in place of a fresh start', () => {
  const titles = sourceRows({...all, isInstalled: true}).map(({title}) => title)
  assert.ok(titles.includes('The settings on the box') && !titles.includes('Start fresh'))
})

test('answers from outside pass only with a known source, and Fetch ticks only with Fetch', () => {
  assert.equal(answersOf({source: 'x'}), null)
  assert.equal(answersOf(undefined), null)
  assert.deepEqual(answersOf({source: 'file', 'import-series': true, 'import-recordings': 'yes'}),
    {source: 'file'})
  assert.equal(firstSource({...none, fetch: {recordings: 3}}), 'fresh')
})

test('the choices of last time come back, with every no', () => {
  const first = {lastInstall: null, fetch: {recordings: 32, series: 14, favourites: 0}, file: null}
  const sources = {...first, lastInstall: {recordings: 0, hasSettings: false}}
  const last = (answers, found = sources) =>
    choicesOfLastTime({sources: found, unfinished: {action: 'install', answers}})
  assert.equal(last({source: 'fresh'}, first).source, null)
  assert.deepEqual(last({source: 'fresh', 'import-recordings': false}),
    {source: 'fresh', ticks: {'import-recordings': false}})
  assert.equal(last({source: 'last-install'}).source, null)
  assert.equal(last({source: 'file'}).source, null)
  assert.deepEqual(choicesOfLastTime({sources, unfinished: null}), {source: null, ticks: {}})
})
