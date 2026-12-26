import {test} from 'node:test'
import assert from 'node:assert/strict'
import {favouritesPlan, favouritesText, fetchFavouriteWords, sameChannelName}
  from '../src/fetch-favourites.js'
import {applyFetchImport} from '../src/fetch-import.js'
import {context, recordingRow} from './fetch-fixtures.js'

const sources = (overrides = {}) => ({
  localSettings: {GEN2_FAVORITE_CHANNELS: [10111111, 20222222, 10333333, 10444444, 10555555]},
  recordings: [recordingRow()],
  seriesTags: [],
  lastWatched: [{id: '20222222', title: '9HD'}],
  guideTitles: new Map([['333333', new Set(['news', 'quiz'])]]),
  ...overrides,
})

const guide = new Map([
  ['c-seven', new Set(['news', 'quiz'])],
  ['c-seven70', new Set(['news', 'quiz'])],
])

test('maps favourites by recorded channel number, watched name, then guide titles', () => {
  const plan = favouritesPlan({sources: sources(), context: context({guideTitles: guide})})
  const summary = plan.map((entry) => [entry.channel?.uuid ?? null, entry.by, entry.needsChoice])
  assert.deepEqual(summary, [
    ['c-ten', 'service', false],
    ['c-nine-hd', 'name', false],
    ['c-seven', 'guide', false],
    [null, null, false],
    [null, null, false],
  ])
  assert.deepEqual(plan[1].candidates.map((channel) => channel.number), [9, 90])
})

test('writes one line per channel: UUID, number, name, in Fetch order without repeats', () => {
  const plan = favouritesPlan({sources: sources({localSettings: {
    GEN2_FAVORITE_CHANNELS: [10111111, 20111111, 20222222]}}), context: context()})
  assert.equal(favouritesText(plan), 'c-ten\t1\t10\nc-nine-hd\t9\t9HD Sydney\n')
})

test('writes nothing when no favourite matches', () => {
  const plan = favouritesPlan({sources: sources({localSettings: {}}), context: context()})
  assert.deepEqual(plan, [])
  assert.equal(favouritesText(plan), '')
})

test('a tie between copies of one channel picks the HD copy, then the lower number, unasked', () => {
  assert.equal(sameChannelName([{name: 'SBS ONE HD'}, {name: 'SBS ONE'}]), true)
  assert.equal(sameChannelName([{name: '9HD Sydney'}, {name: '9HD Sydney'}]), true)
  assert.equal(sameChannelName([{name: 'SBS'}, {name: 'SBS World Movies'}]), false)
})

test('the favourite is named by its Fetch channel, or by what it showed', () => {
  assert.equal(fetchFavouriteWords({fetchName: 'SBS ONE', fetchNumber: 3}),
    'was SBS ONE (channel 3)')
  assert.equal(fetchFavouriteWords({fetchName: null, fetchShows: ['World News', 'The Movie Show']}),
    'showed World News and The Movie Show')
  assert.equal(fetchFavouriteWords({fetchName: null, fetchShows: []}), null)
})

test('a real tie asks with the shows Fetch had on that favourite', async () => {
  const questions = []
  const ui = {confirm: async () => false, info: () => {}, warn: () => {},
    choose: async (question, options) => questions.push([question, options]) && 0}
  const sbs = {uuid: 'a', number: 3, name: 'SBS'}
  const movies = {uuid: 'b', number: 32, name: 'SBS World Movies'}
  await applyFetchImport({shell: {}, client: {}, ui, plan: {recordings: [], relink: [], series: [],
    favourites: [{position: 7, fetchId: '10391140', fetchName: null,
      fetchShows: ['World News', 'The Movie Show'], channel: sbs, needsChoice: true,
      candidates: [sbs, movies]}],
    existingFavourites: [], settings: [], currentSettings: '', context: {}}})
  assert.deepEqual(questions, [['On Fetch, favourite 8 showed World News and The Movie Show. ' +
    'Which channel is it?', ['3 SBS', '32 SBS World Movies']]])
})
