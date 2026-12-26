import './vue-runtime.mjs'
import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const {clashText, dayChoices, diskText, firstForm, guideText, lengthText, recordLabel} =
  await import('../web/record-by-time.js')

const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-by-time-'))
const children = []
const headers = {'X-Freetvbox': '1', 'Content-Type': 'application/json'}
let base = ''
let mockBox = ''
let token = ''

const send = (route, {method = 'GET', body} = {}) => fetch(`${base}/api/v1/${route}`,
  {method, headers, body: body && JSON.stringify(body)})

const override = (values) => fetch(`${mockBox}/mock/by-time`,
  {method: 'POST', body: JSON.stringify(values)})

const eveningRequest = async () => {
  const {channels, today} = await (await send('scheduled/by-time')).json()
  const [, [tomorrow]] = dayChoices(today, 2)
  return {channel: channels.find(({number}) => number === 9).uuid, day: tomorrow,
    start: '20:30', end: '23:00', name: 'Carols & "Candles" 100% <b>', skips: []}
}

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  mockBox = `http://127.0.0.1:${mock.freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  headers.Authorization = `Bearer ${token}`
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(mock.tvheadendPort),
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('a recording by time keeps its name and is marked in Scheduled', async () => {
  const request = await eveningRequest()
  const check = await (await send('scheduled/by-time/check', {method: 'POST', body: request})).json()
  assert.equal(check.ready, true)
  const response = await send('scheduled/by-time', {method: 'POST', body: request})
  assert.equal(response.status, 200)
  const {uuid, name} = await response.json()
  assert.equal(name, request.name)
  const {recordings} = await (await send('scheduled')).json()
  const entry = recordings.find((recording) => recording.uuid === uuid)
  assert.equal(entry.title, request.name)
  assert.equal(entry.by_time, true)
  assert.equal(entry.stop - entry.start, 150 * 60)
  assert.equal(recordings.filter((recording) => recording.by_time).length, 1)
})

test('the answer of the box reaches the page when it refuses', async () => {
  const request = await eveningRequest()
  const equal = await send('scheduled/by-time', {method: 'POST',
    body: {...request, end: request.start}})
  assert.equal(equal.status, 409)
  assert.deepEqual(await equal.json(),
    {error: 'Choose an end time within 12 hours of the start time'})
  const skips = [{uuid: 'a'.repeat(32), title: 'Farmer Wants a Wife', network: 'Seven'}]
  await override({check: {clash: {networks: 5, tuners: 4, skips}}})
  assert.equal((await send('scheduled/by-time', {method: 'POST', body: request})).status, 409)
  const agreed = await send('scheduled/by-time', {method: 'POST',
    body: {...request, skips: ['a'.repeat(32)]}})
  assert.equal(agreed.status, 200)
  await override({})
})

test('the routes need a paired device and the app header', async () => {
  const bare = await fetch(`${base}/api/v1/scheduled/by-time`, {method: 'POST', body: '{}'})
  assert.equal(bare.status, 401)
  const noHeader = await fetch(`${base}/api/v1/scheduled/by-time`,
    {method: 'POST', body: '{}', headers: {Cookie: `ftb_token=${token}`}})
  assert.equal(noHeader.status, 403)
})

test('the first form starts at the next half hour, over midnight on the next day', () => {
  const channels = [{uuid: 'abc'}]
  assert.deepEqual(firstForm({channels, today: '2026-12-31', time: '20:10'}),
    {channel: 'abc', day: '2026-12-31', start: '20:30', end: '21:30', name: null})
  assert.deepEqual(firstForm({channels, today: '2026-12-31', time: '23:30'}),
    {channel: 'abc', day: '2027-01-01', start: '00:00', end: '01:00', name: null})
})

test('days are named from the date of the box', () => {
  const days = dayChoices('2026-12-30', 4)
  assert.deepEqual(days, [['2026-12-30', 'Today, Wed 30 Dec'],
    ['2026-12-31', 'Tomorrow, Thu 31 Dec'], ['2027-01-01', 'Fri 1 Jan'],
    ['2027-01-02', 'Sat 2 Jan']])
})

test('the length names the day when the recording ends on the next one', () => {
  assert.equal(lengthText({minutes: 150, next_day: false, end_day: '2026-12-23'}), '2h 30 min')
  assert.equal(lengthText({minutes: 180, next_day: true, end_day: '2026-12-24'}),
    '3h\u00a0· Ends Thu 24 Dec')
})

test('guide and disk lines read as approved', () => {
  assert.equal(guideText({guide: {title: 'Quiz Night Live', count: 4}}),
    'In the Guide: Quiz Night Live and 3 more')
  assert.equal(guideText({guide: {title: 'Quiz Night Live', count: 1}}),
    'In the Guide: Quiz Night Live')
  assert.equal(guideText({guide: {title: '', count: 0}}), 'Nothing in the Guide for this time')
  assert.equal(diskText({disk: {needed_gb: 4, free_gb: 841, fits: true}}),
    'Uses about 4GB. 841GB free.')
  assert.equal(diskText({disk: {needed_gb: 4, free_gb: 2, fits: false}}),
    'Uses about 4GB. Only 2GB free.')
})

test('a clash names what is skipped, and the button names other networks only', () => {
  const clashWith = (...skips) => ({clash: {networks: 5, tuners: 4, skips}})
  const farmer = {uuid: 'a', title: 'Farmer Wants a Wife', network: 'Seven'}
  assert.equal(clashText(clashWith(farmer)),
    'Clash: 5 networks, 4 tuners. Farmer Wants a Wife on Seven will be skipped.')
  assert.equal(recordLabel(clashWith(farmer)), 'Record and skip Seven')
  const own = {uuid: 'new', title: 'Carols by Candlelight', network: 'Nine'}
  assert.equal(clashText(clashWith(own)),
    'Clash: 5 networks, 4 tuners. Carols by Candlelight on Nine will be skipped.')
  assert.equal(recordLabel(clashWith(own)), 'Record')
  const both = clashWith(farmer, {uuid: 'b', title: 'The Block', network: 'Seven'},
    {uuid: 'c', title: 'MasterChef', network: 'Ten'})
  assert.equal(clashText(both), 'Clash: 5 networks, 4 tuners. ' +
    'Farmer Wants a Wife and The Block on Seven and MasterChef on Ten will be skipped.')
  assert.equal(recordLabel(both), 'Record and skip Seven and Ten')
  assert.equal(recordLabel(null), 'Record')
})
