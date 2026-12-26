import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {filterNote, guideChannels, listedChannels, radioStations, toggledFavourites}
  from '../web/radio-list.js'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-radio-'))
const children = []
let base = ''
let token = ''
let freetvboxd = ''

const CHANNELS = [
  {uuid: 'abc', number: 2, name: 'ABC TV', definition: 'sd', radio: false},
  {uuid: 'jjj', number: 28, name: 'triple j', definition: 'unknown', radio: true},
  {uuid: 'nine', number: 9, name: '9HD Sydney', definition: 'hd', radio: false},
  {uuid: 'dbl', number: 200, name: 'Double J', definition: 'unknown', radio: true},
]

const call = (method, route, body) => fetch(`${base}${route}`, {method,
  headers: {'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1',
    'Content-Type': 'application/json'},
  body: body === undefined ? undefined : JSON.stringify(body)})

const guide = async () => (await call('GET', '/api/v1/guide')).json()

const lastCall = async () => (await (await fetch(`${freetvboxd}/mock/control`)).json()).calls.at(-1)

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  freetvboxd = `http://127.0.0.1:${freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('the guide lists TV channels only', () => {
  const shown = guideChannels({channels: CHANNELS, channel_filter: 'all'})
  assert.deepEqual(shown.map(({number}) => number), [2, 9])
})

test('a hidden TV channel stays out of the guide', () => {
  const channels = CHANNELS.map((channel) => ({...channel, hidden: channel.number === 2}))
  const shown = guideChannels({channels, channel_filter: 'all'})
  assert.deepEqual(shown.map(({number}) => number), [9])
})

test('the HD filter applies to TV channels', () => {
  const hd = guideChannels({channels: CHANNELS, channel_filter: 'hd'})
  assert.deepEqual(hd.map(({number}) => number), [9])
})

test('the radio list shows each station with what is on now and next', () => {
  const events = [
    {channel: 'jjj', start: 200, stop: 300, title: 'Drive'},
    {channel: 'jjj', start: 100, stop: 200, title: 'Lunch'},
    {channel: 'abc', start: 100, stop: 300, title: 'News'},
  ]
  const stations = radioStations({channels: CHANNELS, events, now: 150})
  assert.deepEqual(stations, [
    {uuid: 'jjj', number: 28, name: 'triple j', now: 'Lunch', next: 'Drive', favourite: false},
    {uuid: 'dbl', number: 200, name: 'Double J', now: '', next: '', favourite: false},
  ])
})

test('favourite stations list first, in favourites order', () => {
  const stations = radioStations({channels: CHANNELS, events: [], now: 0}, ['abc', 'dbl'])
  assert.deepEqual(stations.map(({number, favourite}) => [number, favourite]),
    [[200, true], [28, false]])
})

test('a hidden station drops out of the radio list', () => {
  const channels = CHANNELS.map((channel) => ({...channel, hidden: channel.number === 28}))
  const stations = radioStations({channels, events: [], now: 0})
  assert.deepEqual(stations.map(({number}) => number), [200])
})

test('favourite channels list first, in favourites order, as stations do', () => {
  const guide = {channels: CHANNELS, channel_filter: 'all'}
  assert.deepEqual(guideChannels(guide, ['nine', 'dbl']).map(({number}) => number), [9, 2])
})

test('a favourite channel stays in the guide when the HD filter would drop it', () => {
  const guide = {channels: CHANNELS, channel_filter: 'hd'}
  assert.deepEqual(guideChannels(guide, ['abc']).map(({number}) => number), [2, 9])
})

test('the favourites switch of each kind shows only favourites of that kind', () => {
  const guide = {channels: CHANNELS, channel_filter: 'all', favourites_only: true,
    favourites_only_radio: false}
  const favourites = ['dbl', 'nine']
  assert.deepEqual(listedChannels({guide, favourites, kind: 'tv'}).map(({number}) => number), [9])
  assert.deepEqual(listedChannels({guide, favourites, kind: 'radio'}).map(({number}) => number),
    [200, 28])
  const radioOnly = {...guide, favourites_only: false, favourites_only_radio: true}
  assert.deepEqual(radioStations(radioOnly, favourites).map(({number}) => number), [200])
  assert.deepEqual(guideChannels(radioOnly, favourites).map(({number}) => number), [9, 2])
})

test('a favourites switch with no favourites of its kind shows every channel', () => {
  const guide = {channels: CHANNELS, channel_filter: 'all', favourites_only: true,
    favourites_only_radio: true}
  assert.deepEqual(guideChannels(guide, ['dbl']).map(({number}) => number), [2, 9])
  assert.equal(filterNote({guide, favourites: ['dbl'], kind: 'tv'}), '')
  assert.deepEqual(radioStations(guide, ['abc']).map(({number}) => number), [28, 200])
})

test('the filter note names the switch that is on', () => {
  const guide = {channels: CHANNELS, channel_filter: 'hd', favourites_only: true,
    favourites_only_radio: true}
  assert.equal(filterNote({guide, favourites: ['nine', 'jjj'], kind: 'tv'}),
    'Favourite channels only, as set on the TV')
  assert.equal(filterNote({guide, favourites: ['nine', 'jjj'], kind: 'radio'}),
    'Favourite stations only, as set on the TV')
  assert.equal(filterNote({guide: {...guide, favourites_only: false}, favourites: [], kind: 'tv'}),
    'HD channels only, as set on the TV')
  assert.equal(filterNote({guide: {...guide, favourites_only_radio: false}, favourites: [],
    kind: 'radio'}), '')
})

test('a star change keeps your own streams, which the guide does not list', () => {
  assert.deepEqual(toggledFavourites(['stream-0000000000000001', 'abc'], 'jjj'),
    ['stream-0000000000000001', 'abc', 'jjj'])
})

test('the star adds a station at the end, or removes it', () => {
  assert.deepEqual(toggledFavourites(['abc', 'nine'], 'jjj'), ['abc', 'nine', 'jjj'])
  assert.deepEqual(toggledFavourites(['abc', 'jjj', 'nine'], 'jjj'), ['abc', 'nine'])
})

test('the guide API marks stations', async () => {
  const shown = await guide()
  const station = shown.channels.find(({number}) => number === 28)
  assert.equal(station.radio, true)
  assert.equal(shown.channels.find(({number}) => number === 9).radio, false)
})

test('a station with no programmes comes back with no events', async () => {
  const shown = await guide()
  const quiet = shown.channels.find(({number}) => number === 29)
  assert.equal(quiet.radio, true)
  assert.equal(shown.events.filter(({channel}) => channel === quiet.uuid).length, 0)
})

test('Listen sends the station to the TV through the watch route', async () => {
  const station = (await guide()).channels.find(({number}) => number === 200)
  const response = await call('POST', '/api/v1/watch', {channel: station.uuid})
  assert.equal(response.status, 200)
  const relayed = await lastCall()
  assert.equal(relayed.path, '/watch')
  assert.deepEqual(JSON.parse(relayed.body), {channel: station.uuid})
})
