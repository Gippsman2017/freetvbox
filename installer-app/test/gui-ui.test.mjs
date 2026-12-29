import {OFFLINE_QUESTION} from '../../installer/src/alpine.js'
import {CODE_AGAIN_QUESTION, CODE_QUESTION} from '../../installer/src/computer-pairing.js'
import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {createGuiUi, guiQuestion, promptCopy, PROGRESS_MS} from '../src/gui-ui.js'
import {applyFetchImport} from '../../installer/src/fetch-import.js'
import {clearFetchPlan, drivePlan, erasePlan, installPlan, uninstallPlan, finishPlan, followPlan, bringInPlan, phaseOfLabel,
  LABELS_WITHOUT_PHASE, FOLLOW_LABEL, FETCH_LABEL} from '../../installer/src/phases.js'
import {StepError} from '../../installer/src/ui.js'
import {showProgress} from '../../installer/src/search-progress.js'
import {coreSourcesInApp} from './core-sources.mjs'

const makeUi = ({answers = [], confirmed = null, clock} = {}) => {
  const events = []
  const prompts = []
  const ui = createGuiUi({
    plan: installPlan,
    answers: confirmed,
    ...clock,
    emit: (event) => events.push(event),
    prompt: async (question) => {
      prompts.push(question)
      return answers.shift()
    }
  })
  return {ui, events, prompts}
}

test('the question about the internet has its own words and names its buttons', () => {
  const {title, detail, yesLabel, noLabel, cautious} = promptCopy(OFFLINE_QUESTION)
  assert.equal(title, 'Check the internet connection')
  assert.match(detail, /choose Install anyway\.$/)
  assert.deepEqual([yesLabel, noLabel, cautious], ['Install anyway', 'Stop', true])
})

const stepLabels = () => coreSourcesInApp().flatMap((file) =>
  [...fs.readFileSync(file, 'utf8').matchAll(/ui\.step\(\s*(['`])((?:(?!\1).)*)\1/g)]
    .map(([, , label]) => label.replace(/\$\{[^}]*\}/g, 'x')))

test('every step label that the app can show has a phase', () => {
  const labels = stepLabels()
  assert.ok(labels.length > 30, `found ${labels.length}`)
  const unmapped = labels.filter((label) =>
    [drivePlan, erasePlan, installPlan, uninstallPlan, finishPlan, bringInPlan, clearFetchPlan].every((plan) =>
      phaseOfLabel({plan, label}) === null) &&
    !LABELS_WITHOUT_PHASE.some((pattern) => pattern.test(label)))
  assert.deepEqual(unmapped, [])
})

test('the end of an uninstall has a phase in each plan that follows it', () => {
  const phases = (plan) => [FOLLOW_LABEL, FETCH_LABEL].map((label) => phaseOfLabel({plan, label}))
  assert.deepEqual([uninstallPlan, finishPlan, followPlan].map(phases), [[3, 4], [null, 2], [0, 1]])
})

test('steps move the phases forward and mark earlier ones done', async () => {
  const {ui, events} = makeUi()
  await ui.step('Connect to the box at 192.0.2.40', async () => null)
  await ui.step('Restart the box', async () => null)
  await ui.step('Reconnect at 192.0.2.40', async () => null)
  assert.deepEqual(events.filter(({type}) => type === 'phase'), [
    {type: 'phase', index: 0, status: 'running'},
    {type: 'phase', index: 0, status: 'done'},
    {type: 'phase', index: 1, status: 'done'},
    {type: 'phase', index: 2, status: 'running'}
  ])
})

test('the progress of a copy goes to the page with its phase, and not to the log', async () => {
  const {ui, events} = makeUi()
  const copy = {kind: 'copy', file: '/root/freetvbox/boot.sh', number: 1, files: 2, bytes: 5, total: 9}
  await ui.step('Copy Freetvbox to the box', async () => ui.progress(copy))
  assert.deepEqual(events.at(-1), {type: 'progress', index: 1, ...copy})
  assert.ok(ui.log().every((line) => !line.includes('boot.sh')))
})

test('a wrong code is asked again in its own words, and Cancel gives no code', async () => {
  const {ui, prompts} = makeUi({answers: ['111111', null]})
  assert.equal(await ui.ask(CODE_QUESTION), '111111')
  assert.equal(await ui.ask(CODE_AGAIN_QUESTION), null)
  assert.deepEqual(prompts.map(({title, noLabel, code}) => [title, noLabel, code]),
    [['Type the code from the TV', 'Cancel', true], ['That code isn’t right. Try again.', 'Cancel', true]])
})

test('a step label without a phase stays in the current phase', async () => {
  const {ui, events} = makeUi()
  await ui.step('Copy Freetvbox to the box', async () => null)
  await ui.step('Check this network for a box from an earlier install', async () => null)
  assert.equal(ui.phase(), 1)
  assert.equal(events.filter(({status}) => status === 'running').length, 1)
})

test('copy, search and import lines reach the window as progress of their step', async () => {
  const {ui, events} = makeUi({clock: {now: () => 0, later: (send) => send()}})
  const search = {kind: 'channels', done: 1, total: 5, channels: ['ABC TV'], added: ['ABC TV']}
  const copy = {kind: 'copy', file: '/root/boot.sh', number: 1, files: 2, bytes: 5, total: 10}
  await ui.step('Copy Freetvbox to the box', async () => ui.progress(copy))
  await ui.step('Set up TVHeadend and scan channels', async () => showProgress({ui, event: search}))
  ui.info('6 of 32')
  ui.info('Kept recordings left on the box.')
  assert.deepEqual(events.filter(({type}) => type === 'progress'), [
    {...copy, type: 'progress', index: 1}, {...search, type: 'progress', index: 4},
    {kind: 'import', done: 6, total: 32, type: 'progress', index: 4}])
})

test('progress reaches the window 5 times a second at most, and the last value always does', async () => {
  const time = {now: 0, timer: null}
  const {ui, events} = makeUi({clock: {now: () => time.now,
    later: (send, ms) => { time.timer = {send, at: time.now + ms}; return time.timer },
    cancelLater: () => { time.timer = null }}})
  await ui.step('Copy Freetvbox to the box', async () => {
    for (; time.now < 1000; time.now += 10) {
      if (time.timer && time.now >= time.timer.at) time.timer.send()
      ui.progress({file: 'a', bytes: time.now, total: 1000})
    }
    time.timer.send()
  })
  const sent = events.filter(({type}) => type === 'progress')
  assert.ok(sent.length <= 1000 / PROGRESS_MS + 1, `sent ${sent.length}`)
  assert.equal(sent.at(-1).bytes, 990)
})

test('a late progress line of one step never shows in the next', async () => {
  const timers = []
  const {ui, events} = makeUi({clock: {now: () => 0, later: (send) => timers.push(send),
    cancelLater: () => timers.splice(0)}})
  await ui.step('Copy Freetvbox to the box', async () => {
    ui.progress({file: 'a', bytes: 1, total: 2})
    ui.progress({file: 'b', bytes: 2, total: 2})
  })
  await ui.step('Restart the box', async () => null)
  timers.forEach((send) => send())
  assert.equal(events.filter(({type}) => type === 'progress').length, 1)
})

test('a failed step throws a StepError and keeps the advice', async () => {
  const {ui} = makeUi()
  const cause = Object.assign(new Error('No TV signal on any frequency.'), {advice: 'Check it.'})
  await assert.rejects(ui.step('Find TV channels on each frequency (takes a few minutes)',
    async () => { throw cause }), (error) => error instanceof StepError &&
    error.advice === 'Check it.' && error.cause === cause)
})

test('fail marks the current phase failed with the message and advice', async () => {
  const {ui, events} = makeUi()
  await ui.step('Start TVHeadend', async () => null)
  ui.fail({message: 'Alpine did not start.', advice: 'Click Try again.'})
  assert.deepEqual(events.at(-1), {type: 'phase', index: 3, status: 'failed',
    message: 'Alpine did not start.', advice: 'Click Try again.'})
})

test('the install question is already answered by the Install button', async () => {
  const {ui, prompts} = makeUi()
  assert.equal(await ui.confirm('Install Freetvbox on this box?'), true)
  assert.equal(prompts.length, 0)
})

test('the uninstall question turns into a yes after the Remove button', async () => {
  const {ui, prompts} = makeUi()
  assert.equal(await ui.ask('Type "uninstall" to go on: '), null)
  assert.equal(await ui.confirm('Uninstall?'), true)
  assert.equal(prompts.length, 0)
})

test('with answers from the page the questions never reach the window', async () => {
  const {ui, prompts} = makeUi({confirmed: {'import-recordings': true, 'import-series': false}})
  assert.equal(await ui.confirm('Move 3 Fetch recordings?', 'import-recordings'), true)
  assert.equal(await ui.confirm('Add 14 series recordings from Fetch (same show, same channel)?',
    'import-series'), false)
  assert.equal(await ui.confirm('Copy subtitles on from Fetch (used after the next restart)?',
    'import-settings'), false)
  assert.equal(await ui.choose('Which channel is Fetch favourite 8?', ['3 SBS ONE HD', '30 SBS ONE'],
    0, {key: 'favourite-tie', label: 'Fetch favourite 8'}), 0)
  assert.equal(prompts.length, 0)
  assert.deepEqual(ui.autoPicks(), [{label: 'Fetch favourite 8', picked: '3 SBS ONE HD'}])
  assert.equal(ui.unasked().length, 1)
})

test('every Fetch import question carries a key for the page', async () => {
  const keys = []
  const ui = {confirm: async (question, key) => keys.push(key) && false,
    choose: async (question, options, chosen, {key} = {}) => keys.push(key) && chosen,
    step: async (label, action) => action(), info: () => {}, warn: () => {}}
  const shell = {run: async () => ({code: 0, output: ''}), upload: async () => {}}
  const channel = {uuid: 'a', number: 3, name: 'SBS ONE HD'}
  await applyFetchImport({shell, client: {}, ui, fixImported: true, plan: {
    recordings: [{}], relink: [{action: 'edit'}], series: [{action: 'create'}],
    favourites: [{position: 0, channel, needsChoice: true, candidates: [channel, channel]}],
    existingFavourites: [], currentSettings: '',
    settings: [{action: 'add', key: 'subtitles', value: 1}],
    parental: {action: 'import', limit: 'pg', level: 40}, context: {}}})
  assert.deepEqual(keys, ['import-recordings', 'fix-imported', 'import-series', 'favourite-tie',
    'import-favourites', 'import-settings', 'import-parental'])
})

test('the pairing code is a text prompt for a code', async () => {
  const {ui, prompts} = makeUi({answers: [' 123 456 ']})
  assert.equal(await ui.ask('Type the code from the TV: '), '123 456')
  assert.equal(prompts[0].kind, 'text')
  assert.equal(prompts[0].code, true)
})

test('choose returns the picked option, or the default for a bad answer', async () => {
  const {ui} = makeUi({answers: [2, 9]})
  assert.equal(await ui.choose('Which channel?', ['A', 'B', 'C'], 0), 2)
  assert.equal(await ui.choose('Which channel?', ['A', 'B', 'C'], 1), 1)
})

test('the adapter is interactive, so pairing with a TV code can run', () => {
  assert.equal(makeUi().ui.interactive(), true)
})

test('closeShells closes every connection a step returned', async () => {
  const {ui} = makeUi()
  const closed = []
  const shell = {run: async () => ({}), close: () => closed.push('telnet')}
  await ui.step('Connect to the box at 192.0.2.40', async () => shell)
  ui.closeShells()
  ui.closeShells()
  assert.deepEqual(closed, ['telnet'])
})

test('finish marks every phase done', async () => {
  const {ui, events} = makeUi()
  await ui.step('Restart once more to prove everything starts by itself', async () => null)
  ui.finish()
  const done = events.filter(({status}) => status === 'done').map(({index}) => index)
  assert.deepEqual(done, [0, 1, 2, 3, 4, 5, 6, 7])
})

test('the log keeps every line for a bug report', async () => {
  const {ui} = makeUi()
  ui.title('Found a Fetch box')
  ui.table([['Tuners', '4']])
  await ui.step('Check the box', async () => null)
  const log = ui.log().map((line) => line.replace(/^\S+ /, ''))
  assert.deepEqual(log,
    ['# Found a Fetch box', '  Tuners: 4', '… Check the box', '✓ Check the box'])
})

const QUESTION_CLI_WORDING = /TVHeadend|\bType\b|\[y\/N\]|--[a-z]|run install/i
const QUESTION_COMMAND = /freetvbox [a-z]/

const fetchImportQuestions = async () => {
  const questions = []
  const ui = {
    confirm: async (question) => {
      questions.push(question)
      return false
    },
    choose: async (question) => {
      questions.push(question)
      return 0
    },
    ask: async (question) => {
      questions.push(question)
      return null
    },
    step: async (_label, action) => action(),
    info: () => {},
    warn: () => {},
    line: () => {}
  }
  const abc = {number: 2, name: 'ABC TV'}
  const plan = ({existingFavourites}) => ({
    recordings: [{}],
    relink: [{action: 'recreate', hasProgress: true}],
    series: [{action: 'create'}],
    favourites: [{position: 0, fetchName: 'ABC', channel: abc, needsChoice: true,
      candidates: [abc, {number: 21, name: 'ABC HD'}]}],
    existingFavourites,
    currentSettings: '',
    settings: [{action: 'add', key: 'subtitles', value: 1}],
    context: {}
  })
  const shell = {run: async () => ({code: 0, output: ''}), upload: async () => {}}
  for (const existingFavourites of [[], [{}]]) {
    await applyFetchImport({shell, client: {}, ui, plan: plan({existingFavourites}),
      fixImported: true})
  }
  return [...new Set(questions)]
}

test('every Fetch-import question reaches the window in GUI wording', async () => {
  const questions = await fetchImportQuestions()
  assert.ok(questions.length >= 6, `found ${questions.length}`)
  assert.deepEqual(questions.filter((question) => question === guiQuestion(question) &&
    !/^On Fetch, favourite \d+ /.test(question)), [])
  assert.deepEqual(questions.map(guiQuestion).filter((text) =>
    QUESTION_CLI_WORDING.test(text) || QUESTION_COMMAND.test(text)), [])
})

test('the window shows the GUI wording for a Fetch-import question', async () => {
  const {ui, prompts} = makeUi({answers: [true]})
  await ui.confirm('Move 35 Fetch recordings into TVHeadend? Files move on the same drive; ' +
    'nothing is copied.')
  assert.deepEqual(prompts[0], {kind: 'confirm', title: 'Import 35 Fetch recordings?',
    detail: 'They move on the same hard drive, so nothing is copied.',
    yesLabel: 'Import 35 recordings', noLabel: 'Skip'})
})

test('a favourite choice is titled by the favourite and has a use button', async () => {
  const {ui, prompts} = makeUi({answers: [1]})
  const picked = await ui.choose('On Fetch, favourite 8 is on SBS. Which channel is it?',
    ['3 SBS ONE HD', '30 SBS ONE'])
  assert.equal(picked, 1)
  assert.equal(prompts[0].title, 'Which channel is Fetch favourite 8?')
  assert.equal(prompts[0].detail, 'On Fetch, favourite 8 is on SBS.')
  assert.equal(prompts[0].yesLabel, 'Use this channel')
})

test('every Fetch-import question has a title, one line of detail and named buttons', async () => {
  const copies = (await fetchImportQuestions()).map(promptCopy)
  assert.ok(copies.length >= 6)
  for (const {title, detail, yesLabel, noLabel} of copies) {
    assert.ok(title && (detail || /^Which channel/.test(title)), title)
    assert.notEqual(yesLabel, 'Yes', title)
    assert.ok(noLabel || /^Which channel/.test(title), title)
  }
})
