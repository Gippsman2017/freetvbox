import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readBoxFacts} from '../src/box-facts.js'

const PLAN = {source: 'websql', recordings: [{}], series: [], favourites: [], existingFavourites: [],
  settings: [], parental: null}

const MAC = '0c:56:5c:00:00:01'

const facts = async ({hasLogin = true, summary = '', code = 0, boxMac = MAC, state = {rootPassword: 'secret'}, ...options} = {}) => {
  const seen = {connects: [], closed: 0}
  const result = await readBoxFacts({host: 'box', mac: MAC, hasLogin: async () => hasLogin,
    loadState: async () => state, saveState: async () => {}, readPlan: async () => PLAN, readSets: async () => [],
    connect: async (access) => {
      seen.connects.push(access)
      return {run: async (command) => (command.startsWith('cat ')
        ? {code: 0, output: `${boxMac}\n`} : {code, output: summary}), close: () => { seen.closed += 1 }}
    }, ...options})
  return {result, seen}
}

test('a computer without a login does not sign in before the person chooses', async () => {
  const {result, seen} = await facts({hasLogin: false})
  assert.deepEqual([result.signedIn, seen.connects], [false, []])
  const asked = await facts({hasLogin: false, ui: {}})
  assert.equal(asked.result.signedIn, true)
})

test('the count has every recording that Delete them deletes', async () => {
  const {result, seen} = await facts({summary: 'freetvbox_recordings=12\nkept_recordings=2'})
  assert.deepEqual([result.recordings, result.kept.recordings, result.sources.fetch.recordings, seen.closed],
    [14, 2, 1, 1])
})

test('a count that is cut or refused is unknown, never zero', async () => {
  const recordings = async (options) => (await facts(options)).result.recordings
  assert.equal(await recordings({summary: 'blocked=A recording is in progress.'}), null)
  assert.equal(await recordings({summary: 'fetch_recordings=3\nfreetvbox_recordings=0'}), null)
  assert.equal(await recordings({summary: 'freetvbox_recordings=0\nkept_recordings=0', code: 255}), null)
  assert.equal(await recordings({summary: 'freetvbox_recordings=0\nkept_recordings=0'}), 0)
})

test('a box with a false name is never signed in to', async () => {
  const {result, seen} = await facts({mac: '../../../../.ssh', ui: {}})
  assert.deepEqual([result.signedIn, seen.connects], [false, []])
})

test('only a computer with the password of the box can finish a stopped uninstall', async () => {
  assert.equal((await facts()).result.canFinish, true)
  assert.equal((await facts({state: {mac: MAC}})).result.canFinish, false)
})

test('a list that cannot be read, or that takes too long, still opens the box', async () => {
  const failed = await facts({readPlan: async () => { throw new Error('no channels') }})
  assert.deepEqual([failed.result.signedIn, failed.result.sources], [true, null])
  assert.equal((await facts({readPlan: async () => { throw new Error('no channels') },
    summary: 'freetvbox_recordings=3\nkept_recordings=0'})).result.recordings, 3)
  const slow = await facts({readPlan: () => new Promise(() => {}), timeoutMs: 5})
  assert.deepEqual([slow.result.sources, slow.seen.closed], [null, 1])
})

test('the facts of another box are never shown', async () => {
  await assert.rejects(facts({boxMac: '0c:56:5c:00:00:02'}), /Another box has this address now/)
})

test('settings that wait from an earlier install are known before a delete', async () => {
  const sets = [{id: '202612212140', recordings: 0, hasSettings: true, onBox: true, summary: {}}]
  const {result} = await facts({summary: 'freetvbox_recordings=1\nkept_recordings=0',
    readSets: async () => sets})
  assert.deepEqual(result.kept, {recordings: 0, hasSettings: true})
  assert.match(result.summary, /settings from your last install and 1 Fetch recording\.$/)
})

test('the name of the installing computer is saved for the day the box is locked', async () => {
  const saved = []
  await facts({summary: 'Lounge-iMac\n', saveState: async (entry) => saved.push(entry)})
  assert.deepEqual(saved, [{mac: MAC, state: {rootPassword: 'secret', installedFrom: 'Lounge-iMac'}}])
  await facts({summary: 'Lounge-iMac\n', state: null, saveState: async () => assert.fail('it saved')})
})
