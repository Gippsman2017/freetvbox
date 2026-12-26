import {test} from 'node:test'
import assert from 'node:assert/strict'
import {importPlan, describe, linkOf, entryConf, relinkPlan, episodeDispOf}
  from '../src/fetch-recordings.js'
import {context, recordingRow} from './fetch-fixtures.js'

test('plans names, skips deleted and duplicate recordings', () => {
  const recordings = [
    {record: 'record1', title: 'Show: A/B', season: 2, episode: 3, start: 1771490000, bytes: 5},
    {record: 'record2', title: 'Show', subtitle: 'Finale', start: 1771490000, bytes: 5},
    {record: 'record3', title: 'Gone', pendingDelete: true, start: 1771490000, bytes: 5},
    {record: 'record4', title: 'Show: A/B', season: 2, episode: 3, duplicateOf: 'record1', bytes: 4},
  ]
  const plan = importPlan({recordings})
  assert.deepEqual(plan.map((entry) => entry.fileName),
    ['Show AB - S02E03 - 2026-02-19.ts', 'Show - Finale - 2026-02-19.ts'])
  assert.equal(importPlan({recordings, includeDeleted: true}).length, 3)
})

test('skips episodes TVHeadend already has, whatever the airing date', () => {
  const recordings = [
    {record: 'record141', title: 'Gogglebox Australia', season: 23, episode: 11, start: 1777500000, bytes: 2},
    {record: 'record900', title: 'New Show', season: 1, episode: 1, start: 1777500000, bytes: 2},
  ]
  const plan = importPlan({recordings,
    importedFileNames: ['Gogglebox Australia - S23E11 - 2026-04-30.ts']})
  assert.deepEqual(plan.map((entry) => entry.record), ['record900'])
})

test('sends the channel by number, the season and episode, and the episode ID', () => {
  const recording = describe({file: {record: 'record7', diskId: '12', bytes: 99},
    meta: recordingRow()})
  const conf = entryConf({recording, link: linkOf({recording, context: context()}),
    filename: '/recordings/Imported/x.ts'})
  assert.equal(conf.channel, 'c-ten')
  assert.equal(conf.channelname, '10')
  assert.equal(conf.episode, 'Season 3.Episode 6')
  assert.equal(conf.uri, 'crid://crid://sydney.ten.ten.au/11111E2222')
  assert.equal(conf.comment, 'fetch-import 12 record7')
  assert.deepEqual(conf.files, [{filename: '/recordings/Imported/x.ts', start: 1771490000,
    stop: 1771494550, size: 99}])
})

test('leaves the channel and episode ID out when nothing matches', () => {
  const recording = describe({file: {record: 'record8', diskId: '13', bytes: 1},
    meta: recordingRow({channelName: 'Unknown', channelNumber: 400, programCRID: ''})})
  const conf = entryConf({recording, link: linkOf({recording, context: context()}),
    filename: '/recordings/Imported/y.ts'})
  assert.equal(conf.channel, undefined)
  assert.equal(conf.uri, undefined)
  assert.equal(conf.channelname, 'Unknown')
})

test('formats the season and episode as TVHeadend shows them', () => {
  assert.equal(episodeDispOf({season: 23, episode: 6}), 'Season 23.Episode 6')
  assert.equal(episodeDispOf({season: null, episode: 4}), 'Episode 4')
  assert.equal(episodeDispOf({season: null, episode: null}), null)
})

test('plans a new entry for a wrong channel and an edit for a missing episode only', () => {
  const rows = [recordingRow({diskId: 12}), recordingRow({diskId: 13, programCRID: ''}),
    recordingRow({diskId: 14})]
  const entries = [
    {uuid: 'wrong', comment: 'fetch-import 12 record1', channel: 'c-ten-hd2', uri: '',
      episode_disp: '', filename: '/recordings/Imported/a.ts', filesize: 5},
    {uuid: 'episode', comment: 'fetch-import 13 record2', channel: 'c-ten', uri: '',
      episode_disp: '', filename: '/recordings/Imported/b.ts', filesize: 5},
    {uuid: 'right', comment: 'fetch-import 14 record3', channel: 'c-ten',
      uri: 'crid://crid://sydney.ten.ten.au/11111E2222', episode_disp: 'Season 3.Episode 6'},
    {uuid: 'other', comment: 'something else'},
  ]
  const plan = relinkPlan({entries, rows, context: context(), progressKeys: new Set(['wrong'])})
  assert.deepEqual(plan.map((change) => [change.entry.uuid, change.action, change.hasProgress]),
    [['wrong', 'recreate', true], ['episode', 'save', false]])
})
