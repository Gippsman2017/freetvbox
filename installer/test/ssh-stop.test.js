import {test} from 'node:test'
import assert from 'node:assert/strict'
import {confirmOrAsk, isDecided} from '../src/ssh-stop.js'
import {REMOVE_KEEPS_QUESTION, REMOVE_QUESTION, SSH_CAUSES, sshStopPage} from '../src/ssh-words.js'
import {didTvWork} from '../src/trial-tv.js'
import {createUi, StepError} from '../src/ui.js'
import {holdTvDuring} from '../src/install-hold.js'
import {reconnectIfNeeded} from '../src/install.js'

const stopped = (sshCause = 'blocked') => new StepError({label: 'Confirm', cause: Object.assign(
  new Error('SSH did not connect: refused'), {code: 'ssh-stopped', sshCause, sshLines: ['SSH ready']})})

const runWith = async ({answers = [], failures = 1, confirms = [], noQuestion = false, ...options}) => {
  const seen = {pages: [], questions: [], confirmed: 0, resumed: 0, removed: 0, stops: []}
  const ui = {
    ...(!noQuestion && {chooseAfterStop: async (page) => {
      seen.pages.push(page)
      return answers.shift()
    }}),
    confirm: async (question) => {
      seen.questions.push(question)
      return confirms.shift()
    }
  }
  seen.error = await confirmOrAsk({ui, onStop: async (stop) => seen.stops.push(stop.sshCause),
    confirm: async () => {
      if (failures-- > 0) throw stopped()
      seen.confirmed += 1
    },
    resume: async () => { seen.resumed += 1 },
    remove: async () => {
      seen.removed += 1
      return {filesRemoved: true}
    }, ...options}).then(() => null, (error) => error)
  return seen
}

test('Try again runs only the SSH step, as often as wanted, then the install goes on', async () => {
  const seen = await runWith({answers: ['again', 'again'], failures: 2, tvWorked: true})
  assert.equal(seen.error, null)
  assert.deepEqual([seen.confirmed, seen.resumed, seen.removed, seen.pages.length], [1, 2, 0, 2])
})

test('no answer, a closed window or a terminal with no person keeps Freetvbox', async () => {
  for (const options of [{answers: [null]}, {answers: [undefined]}, {answers: [false]},
    {answers: ['leave']}, {noQuestion: true}]) {
    const seen = await runWith({...options, keepsTv: true, tvWorked: true})
    assert.deepEqual([seen.confirmed, seen.removed], [0, 0])
    assert.equal(seen.error.code, 'ssh-stopped')
    assert.equal(seen.error.keepsTv, true)
    assert.ok(isDecided(seen.error))
    assert.match(seen.error.message, /isn't finished\. TV and recording worked\.$/)
    assert.doesNotMatch(`${seen.error.message} ${seen.error.advice}`, /version/)
  }
})

test('Remove needs a second yes, and a no shows the page again', async () => {
  const seen = await runWith({answers: ['remove', 'remove'], confirms: [false, true]})
  assert.deepEqual(seen.questions, [REMOVE_QUESTION, REMOVE_QUESTION])
  assert.equal(seen.removed, 1)
  assert.equal(seen.error.code, 'freetvbox-removed')
  assert.match(seen.error.advice, /^The box restarts in Service Mode/)
  const older = await runWith({answers: ['remove'], confirms: [true], canDelete: false,
    remove: async () => { throw new Error('closed') }})
  assert.deepEqual(older.questions, [REMOVE_KEEPS_QUESTION])
  assert.match(older.error.message, /couldn't be removed/)
})

test('another failure of the confirm step is not turned into the SSH page', async () => {
  const failure = new Error('The box did not confirm writing MEMCONFIG.')
  const seen = await runWith({confirm: async () => { throw failure }})
  assert.equal(seen.error, failure)
  assert.deepEqual(seen.pages, [])
  assert.equal(isDecided(failure), false)
})

test('the page says that TV worked only when every TV part passed', () => {
  const live = {part: 'live TV', result: 'passed'}
  const remote = {part: 'the remote', result: 'unsure'}
  assert.equal(didTvWork([live, remote]), true)
  assert.equal(didTvWork([live, {part: 'playback of the test recording', result: 'unsure'}]), false)
  assert.equal(didTvWork(undefined), false)
  for (const cause of Object.keys(SSH_CAUSES)) {
    const {tvLine, message, kept} = sshStopPage({cause, tvWorked: false})
    assert.equal(tvLine, null)
    assert.equal(message, 'Freetvbox started on this box, but this computer couldn\'t connect to it over ' +
      'SSH (port 22), so the install isn\'t finished.')
    assert.match(kept.join(' '), /loses power, the TV shows the Service Mode screen/)
  }
})

test('in a terminal with nobody at it, the choice after the stop is never Remove', async () => {
  const ui = createUi({quiet: true, assumeYes: true})
  assert.equal(await ui.chooseAfterStop(sshStopPage({cause: 'blocked'})), null)
})

test('the TV is free after a kept install, and shows a stop after any other failure', async () => {
  const actionsAfter = async (error) => {
    const actions = []
    const shell = {run: async () => ({code: 0, output: ''})}
    await holdTvDuring({shell, call: async ({action}) => actions.push(action), work: async (tvHold) => {
      tvHold.beatAt('192.0.2.1')
      throw error
    }}).catch(() => {})
    return actions
  }
  assert.deepEqual(await actionsAfter(Object.assign(new Error('x'), {keepsTv: true})), ['beat', 'done'])
  assert.deepEqual(await actionsAfter(new Error('x')), ['beat', 'stopped'])
})

const boxShell = (output) => ({run: async () => ({code: 0, output}), close: () => {}})
const deadShell = {run: async () => { throw new Error('closed') }, close: () => {}}
const reconnect = async ({before, connect}) => {
  const trialRun = {session: before}
  const ui = {step: async (_label, work) => work()}
  const error = await reconnectIfNeeded({ui, address: '192.0.2.1', secrets: {}, trialRun, connect,
    tvHold: {useShell: () => {}}}).then(() => null, (reason) => reason)
  return {trialRun, error}
}

test('Try again uses the open session, or logs in again, or says that the box restarted', async () => {
  const running = boxShell('STILL_RUNNING')
  const same = await reconnect({before: running, connect: assert.fail})
  assert.equal(same.error, null)
  const again = await reconnect({before: deadShell, connect: async () => running})
  assert.equal(again.trialRun.session, running)
  const silent = await reconnect({before: deadShell, connect: async () => { throw new Error('no reply') }})
  assert.equal(silent.error.sshCause, 'no-reply')
  const restarted = await reconnect({before: deadShell, connect: async () => boxShell('')})
  assert.equal(restarted.error.code, 'box-restarted')
  assert.ok(isDecided(restarted.error))
})
