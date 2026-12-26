import {beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const fakeDialog = () => {
  const closing = []
  return {open: false, returnValue: '', asked: 0,
    addEventListener: (_, listener) => closing.push(listener),
    showModal() {
      this.open = true
      this.asked++
    },
    async close(value) {
      this.open = false
      this.returnValue = value
      await Promise.all(closing.splice(0).map((listener) => listener()))
    }}
}
const dialog = fakeDialog()
const page = {classList: {toggle: () => {}}}
globalThis.document = {getElementById: (id) => (id === 'confirm' ? dialog : page),
  querySelector: () => null, querySelectorAll: () => [], createElement: () => ({content: {}})}

const {askToDelete, deleteNowQuestion, deleteQuestion, emptyQuestion, goneText, partlyDone, totalText} =
  await import('../web/recording-changes.js')
const {deleteRecordings, deleteRecordingsNow, protectRecordings, readKeepDeleted, recordingsStore,
  restoreRecordings, setProtected} = await import('../web/stores/recordings.js')
const {deletedText, joinWholeFacts, namesText} = await import('../web/format.js')

const recording = (uuid, title = uuid, more = {}) => ({uuid, title, subtitle: 'Episode 1',
  start: 1, size: 1e9, ...more})
const LIST = [recording('a', 'Vera'), recording('b', 'Hard Quiz'), recording('c', 'Vera')]
let calls
let answers
let replies
let settings

beforeEach(() => {
  calls = []
  answers = {}
  replies = {}
  settings = {}
  let open = 0
  globalThis.fetch = async (url, {method}) => {
    const call = `${method} ${url.replace('/api/v1/', '')}`
    if (call === 'GET settings') {
      return new Response(JSON.stringify(settings ?? {error: 'Busy'}), {status: settings ? 200 : 503})
    }
    if (method === 'GET') return new Response(JSON.stringify({recordings: LIST}))
    assert.equal(open, 0, 'one request at a time')
    open++
    await new Promise((resolve) => setTimeout(resolve, 2))
    open--
    calls.push(call)
    const status = answers[call] ?? 200
    const error = status === 404 ? 'No recording with that id' : 'No response from the box'
    return new Response(JSON.stringify(status === 200 ? replies[call] ?? {} : {error}), {status})
  }
  recordingsStore.recordings = [...LIST]
  recordingsStore.deleted = [...LIST]
  recordingsStore.keepsDeleted = true
})

test('many recordings move to Deleted one request at a time', async () => {
  assert.deepEqual(await deleteRecordings(LIST), ['moved', 'moved', 'moved'])
  assert.deepEqual(calls, ['DELETE recordings/a', 'DELETE recordings/b', 'DELETE recordings/c'])
})

test('the toast follows what the box did, also when the setting changes part way', async () => {
  replies['DELETE recordings/b'] = {deleted: 'b'}
  const done = await deleteRecordings(LIST)
  assert.deepEqual(done, ['moved', 'deleted', 'moved'])
  assert.equal(goneText({done, picked: true}), '2 recordings moved to Deleted. 1 recording deleted')
  assert.equal(goneText({done: ['moved'], picked: false}), 'Moved to Deleted')
  assert.equal(goneText({done: ['deleted'], picked: false}), 'Recording deleted')
  assert.equal(goneText({done: ['deleted', 'deleted'], picked: true}), '2 recordings deleted')
})

test('Keep deleted recordings is on until the box says off', async () => {
  settings = {keep_deleted_recordings: false}
  await readKeepDeleted()
  assert.equal(recordingsStore.keepsDeleted, false)
  settings = {}
  await readKeepDeleted()
  assert.equal(recordingsStore.keepsDeleted, true)
})

test('no promise of a restore when the setting can not be read', async () => {
  settings = null
  await askToDelete({recordings: [LIST[1]]})
  assert.equal(recordingsStore.keepsDeleted, false)
  await dialog.close('cancel')
  assert.deepEqual(calls, [])
})

test('a double tap on Delete asks once and deletes once', async () => {
  dialog.asked = 0
  const taps = [askToDelete({recordings: LIST}), askToDelete({recordings: LIST})]
  await Promise.all(taps)
  await askToDelete({recordings: LIST})
  assert.equal(dialog.asked, 1)
  const running = dialog.close('delete')
  await askToDelete({recordings: LIST})
  assert.equal(dialog.asked, 1)
  await running
  assert.deepEqual(calls, ['DELETE recordings/a', 'DELETE recordings/b', 'DELETE recordings/c'])
})

test('protect, restore and delete now use their own routes', async () => {
  await protectRecordings(LIST.slice(0, 1))
  await restoreRecordings(LIST.slice(0, 1))
  await deleteRecordingsNow(LIST.slice(0, 1))
  assert.deepEqual(calls, ['PATCH recordings/a', 'POST recordings/a/restore',
    'DELETE recordings/deleted/a'])
})

test('a refusal stops the run and says how many changed', async () => {
  answers['DELETE recordings/b'] = 502
  const error = await deleteRecordings(LIST).then(() => null, (failure) => failure)
  assert.equal(error.done, 1)
  assert.deepEqual(calls, ['DELETE recordings/a', 'DELETE recordings/b'])
  assert.equal(partlyDone({done: error.done, total: 3, message: error.message}),
    '1 of 3 recordings changed. No response from the box.')
  assert.equal(partlyDone({done: 0, total: 3, message: 'Offline.'}), 'Offline.')
})

test('a recording that the TV has removed since does not stop the others', async () => {
  for (const [change, route] of [[deleteRecordings, 'DELETE recordings/a'],
    [deleteRecordingsNow, 'DELETE recordings/deleted/a'],
    [restoreRecordings, 'POST recordings/a/restore'], [protectRecordings, 'PATCH recordings/a']]) {
    calls = []
    answers = {[route]: 404}
    const error = await change(LIST).then(() => null, (failure) => failure)
    assert.equal(calls.length, 3, route)
    assert.equal(partlyDone({done: error.done, total: 3, message: error.message}),
      '2 of 3 recordings changed. No recording with that id.')
  }
})

test('a recording that the TV has removed goes from the page at the next tap on Protect', async () => {
  const gone = recording('gone')
  recordingsStore.recordings = [...LIST, gone]
  answers['PATCH recordings/gone'] = 404
  await assert.rejects(setProtected(gone, true), {status: 404})
  await new Promise((resolve) => setTimeout(resolve, 10))
  assert.deepEqual(recordingsStore.recordings.map(({uuid}) => uuid), ['a', 'b', 'c'])
})

test('the questions match the approved wording', () => {
  const one = [LIST[1]]
  const two = LIST.slice(0, 2)
  assert.deepEqual(deleteQuestion({recordings: one, keepsDeleted: true}), {
    title: 'Move to Deleted?', body: 'Hard Quiz, Episode 1. You can restore it from Deleted.',
    action: 'Move to Deleted', undoable: true})
  assert.deepEqual(deleteQuestion({recordings: two, keepsDeleted: true, picked: true}), {
    title: 'Move 2 recordings to Deleted?',
    body: 'Vera and Hard Quiz. You can restore them from Deleted.',
    action: 'Move to Deleted', undoable: true})
  assert.deepEqual(deleteQuestion({recordings: one, keepsDeleted: false}), {
    title: 'Delete this recording?', body: 'Hard Quiz, Episode 1. This can’t be undone.',
    action: 'Delete'})
  assert.deepEqual(deleteQuestion({recordings: two, keepsDeleted: false, picked: true}), {
    title: 'Delete 2 recordings?', body: 'Vera and Hard Quiz. This can’t be undone.',
    action: 'Delete'})
  assert.deepEqual(deleteNowQuestion({recordings: one, picked: true}), {
    title: 'Delete 1 recording now?', body: 'Hard Quiz, Episode 1. This can’t be undone.',
    action: 'Delete now'})
  assert.equal(emptyQuestion(LIST).body, `${totalText(LIST)}. This can’t be undone.`)
  assert.equal(totalText(LIST), '3\u00a0recordings\u00a0· 3.0GB')
})

test('a long list of names ends with a count, and a show is named once', () => {
  assert.equal(namesText(['Vera', 'Hard Quiz', 'Vera']), 'Vera and Hard Quiz')
  assert.equal(namesText(['A', 'B', 'C', 'D']), 'A, B, C and D')
  assert.equal(namesText(['A', 'B', 'C', 'D', 'E']), 'A, B, C and 2 more')
})

test('the day of a deletion', () => {
  const now = new Date(2026, 11, 22, 19, 0)
  const at = (...date) => new Date(2026, ...date).getTime() / 1000
  assert.equal(deletedText(at(11, 22, 1), now), 'Deleted today')
  assert.equal(deletedText(at(11, 21, 23), now), 'Deleted yesterday')
  assert.equal(deletedText(at(11, 17), now), 'Deleted Thu')
  assert.equal(deletedText(at(11, 3), now), 'Deleted 3 Dec')
  assert.equal(deletedText(0, now), 'Deleted')
})

test('a fact line breaks only after a separator', () => {
  const line = joinWholeFacts(['SBS ONE', 'Sun 20 Dec', '', '30 min'])
  assert.deepEqual(line.split(' '), ['SBS\u00a0ONE\u00a0·', 'Sun\u00a020\u00a0Dec\u00a0·',
    '30\u00a0min'])
})
