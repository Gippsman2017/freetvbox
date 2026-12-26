import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {startMcp} from './mcp-client.mjs'

const HOUR = 3600
const GRID = '/api/epg/events/grid'
const now = () => Math.floor(Date.now() / 1000)
const iso = (seconds) => new Date(seconds * 1000).toISOString()
let mcp
let events

const bookings = async () => (await mcp.seen())
  .filter((line) => /create_by_event|autorec\/create|POST \/schedule\/by-time$/.test(line)).length

const booksNothing = async (name, input) => {
  const before = await bookings()
  const answer = await mcp.call(name, input)
  assert.equal(answer.failed, true, JSON.stringify([input, answer.booked]))
  assert.equal(await bookings(), before, JSON.stringify(input))
  return answer
}

const guideHolds = (entries) => mcp.fixRecorder({path: GRID, status: 200, body: {entries}})

const renamed = (count, titleOf) => events.slice(0, count)
  .map((event, index) => ({...event, title: titleOf(index)}))

before(async () => {
  mcp = await startMcp()
  const {entries} = await mcp.json(`${mcp.recorder}${GRID}?limit=5000`)
  events = entries.filter(({start, channelNumber}) =>
    start > now() + 600 && Number(channelNumber) < 28)
})
beforeEach(async () => {
  await mcp.newKey()
  await mcp.fixRecorder({path: GRID})
})
after(() => mcp?.stop())

test('a recording never ends or starts at a word that is not one exact time', async () => {
  const soon = iso(now() + HOUR)
  for (const end of ['tonight', 'Tonight', 'today', 'tomorrow', 'now', soon.slice(0, 10),
    `${soon.slice(0, 10)}Z`]) {
    const {code, message} = await booksNothing('record_time_span',
      {channel: '2', start: 'now', end})
    assert.equal(code, 'bad_input', end)
    assert.ok(message.startsWith(`end cannot be "${end}"`), message)
    assert.match(message, /Ask the person for the time.*such as 2026-12-24T20:30\. The end of that/)
  }
  const later = iso(now() + 3 * 24 * HOUR)
  for (const start of ['tonight', 'today', 'tomorrow', later.slice(0, 10)]) {
    const {code, message} = await booksNothing('record_time_span',
      {channel: '2', start, end: later})
    assert.equal(code, 'bad_input', start)
    assert.match(message, /^start cannot be .*20:30, or now\. The end of that day is 20/)
  }
  const wrong = await booksNothing('record_time_span',
    {channel: '2', start: 'now', end: 'midnight'})
  assert.equal(wrong.message,
    'end must be a time such as 2026-12-24T20:30 or 2026-12-24T20:30+11:00.')
  const booked = await mcp.call('record_time_span', {channel: '2', start: 'now', end: soon})
  assert.equal(Math.floor(Date.parse(booked.booked.stop.local) / 60000),
    Math.floor(Date.parse(soon) / 60000))
})

test('an hour that comes twice is refused, unless the offset says which one', async (context) => {
  const TZ = 'Australia/Sydney'
  const box = await startMcp({env: {TZ}, webEnv: {TZ}})
  context.after(box.stop)
  const twice = await box.call('record_time_span',
    {channel: '2', start: '2027-04-04T02:30', end: '2027-04-04T05:00'})
  assert.equal(twice.code, 'no_such_time')
  const exact = await box.call('record_time_span',
    {channel: '2', start: '2027-04-04T02:30+10:00', end: '2027-04-04T05:00'})
  assert.match(exact.message, /in the next 14 days/)
})

test('a date in the guide actions is the whole day', async () => {
  const {programmes} = await mcp.call('whats_on',
    {channel: '2', at: iso(now() + 48 * HOUR).slice(0, 10), limit: 50})
  const last = Date.parse(programmes.at(-1).stop.local) - Date.parse(programmes[0].start.local)
  assert.ok(last >= 23 * HOUR * 1000, programmes.length)
})

test('a title that is not equal never books, also when one title is left', async () => {
  await guideHolds(renamed(2, (index) => ['Lantern Street', 'lantern street'][index]))
  const one = await booksNothing('record_programme', {title: 'Lantern'})
  assert.deepEqual([one.code, one.choices.map(({title}) => title), one.more_choices],
    ['title_unclear', ['Lantern Street'], undefined])
  const series = await booksNothing('record_programme', {title: 'Lantern', scope: 'series'})
  assert.equal(series.code, 'title_unclear')
  const inside = await booksNothing('record_programme', {title: 'Street'})
  assert.deepEqual([inside.code, inside.choices.map(({title}) => title)],
    ['title_unclear', ['Lantern Street']])
  await mcp.fixRecorder({path: GRID})
  const booked = await mcp.call('record_programme', {programme_id: one.choices[0].programme_id})
  assert.ok(booked.booked, booked.message)
})

test('a search that is cut short gives choices and no booking', async () => {
  await guideHolds(renamed(60, (index) => index === 30 ? 'News Breakfast' : `ABC News ${index}`))
  const {code, choices, more_choices: more} = await booksNothing('record_programme',
    {title: 'News'})
  assert.deepEqual([code, choices.length, choices[0].title, more],
    ['title_unclear', 10, 'News Breakfast', true])
})

test('the equal title is found behind sixty others', async () => {
  const set = (event, change) => mcp.json(`${mcp.recorder}/mock/event?id=${event.eventId}&set=${
    encodeURIComponent(JSON.stringify(change))}`)
  const later = events.filter(({start}) => start > now() + 24 * HOUR)
  for (const [index, event] of events.slice(0, 62).entries()) {
    await set(event, {title: `Owl News ${index}`})
  }
  await set(later.at(-1), {title: 'Owl News'})
  const {booked, message} = await mcp.call('record_programme', {title: 'Owl News'})
  assert.equal(booked?.start.local && Date.parse(booked.start.local) / 1000, later.at(-1).start,
    message)
})

test('an equal title at the edge of a cut list is not sure', async () => {
  const many = (last) => [...Array.from({length: 499}, (_, index) => ({...events[0],
    title: 'Quiz', start: now() - 60, stop: now() + HOUR, eventId: 900000 + index})),
  {...events[0], title: 'Quiz', eventId: 900600, ...last}]
  await guideHolds(many({start: now() - 60, stop: now() + HOUR}))
  assert.equal((await booksNothing('record_programme', {title: 'Quiz'})).code, 'title_unclear')
  await guideHolds(many({}))
  assert.equal((await booksNothing('record_programme', {title: 'Quiz'})).code, 'title_unclear')
})

test('a title on another channel gives choices, and a long title in another script is found',
  async () => {
    const first = events.at(-9)
    const title = 'é'.repeat(58)
    await mcp.json(`${mcp.recorder}/mock/event?id=${first.eventId}&set=${
      encodeURIComponent(JSON.stringify({title}))}`)
    const other = first.channelNumber === '3' ? '7' : '3'
    const {code, choices} = await booksNothing('record_programme', {title, channel: other})
    assert.deepEqual([code, choices.length, choices[0].channel_name],
      ['title_unclear', 1, first.channelName])
    assert.equal((await mcp.call('record_programme', {title})).booked?.title, title)
  })

test('a title or a name with a line break stays one line in the log and on the box', async () => {
  const waits = await mcp.call('record_programme',
    {title: 'Bad\nWEB AGENT NAME=x', scope: 'when_shown'})
  assert.equal(waits.booked.title, 'Bad WEB AGENT NAME=x')
  for (const body of [{title: 'Worse\nWEB TITLE=y'}, {words: 'worst\u000b\nWEB WORDS=z'}]) {
    const response = await fetch(`${mcp.base}/api/v1/watchlist`, {method: 'POST',
      headers: {Authorization: `Bearer ${mcp.token}`}, body: JSON.stringify(body)})
    assert.ok([200, 422].includes(response.status), await response.text())
  }
  const [event] = events
  await guideHolds([{...event, title: 'Broken\nWEB SERIES'}])
  await mcp.fixRecorder({path: '/api/epg/events/load', status: 200,
    body: {entries: [{...event, title: 'Broken\nWEB SERIES'}]}})
  await mcp.call('record_programme',
    {programme_id: `${event.channelUuid}:${event.start}`, scope: 'series'})
  await mcp.fixRecorder({path: '/api/epg/events/load'})
  const span = await mcp.call('record_time_span', {channel: '7', start: iso(now() + 5 * HOUR),
    end: iso(now() + 6 * HOUR), name: 'Party\nWEB NAME=q'})
  assert.equal(span.booked.title, 'Party WEB NAME=q')
  const {calls} = await mcp.json(`${mcp.box}/mock/control`)
  assert.ok(!JSON.stringify(calls).includes('Party\\n'))
  const forged = mcp.log().split('\n').filter((line) =>
    /^WEB (AGENT NAME=x|TITLE|WORDS|SERIES$)/.test(line))
  assert.deepEqual(forged, [])
  assert.match(mcp.log(), /WEB SERIES TITLE=Broken WEB SERIES CHANNEL/)
  assert.equal((await mcp.call('record_programme', {title: '\n\n\n'})).code, 'bad_input')
})

test('numbers out of range from the recorder give no time and no wrong order', async () => {
  const later = events.slice(0, 3)
  await guideHolds([{...later[0], title: 'Owl One', start: 1e300, stop: 1e300},
    {...later[1], title: 'Owl Two', start: 5e10, stop: 5e10 + HOUR},
    {...later[2], title: 'Owl Three', start: later[2].start, stop: later[2].stop}])
  const {programmes} = await mcp.call('search_guide', {text: 'Owl'})
  assert.deepEqual(programmes.map(({title, start}) => [title, Boolean(start)]),
    [['Owl One', false], ['Owl Two', false], ['Owl Three', true]])
  assert.ok(programmes.every(({start}) => !start || start.local.length === 25))
  const {entries: [first]} = await mcp.json(`${mcp.recorder}/api/channel/grid`)
  const numbers = [2147483647, -2147483648, 5, -7, 2147483646, 1e300]
  await mcp.fixRecorder({path: '/api/channel/grid', status: 200, body: {entries: numbers.map(
    (number, index) => ({...first, number, uuid: String(index).padStart(32, 'b')}))}})
  const response = await fetch(`${mcp.base}/api/v1/guide`,
    {headers: {Authorization: `Bearer ${mcp.token}`}})
  await mcp.fixRecorder({path: '/api/channel/grid'})
  const {channels} = await response.json()
  assert.deepEqual(channels.map(({number}) => number),
    [-2147483648, -7, 5, 2147483646, 2147483647, 2147483647])
})

test('a title of the guide with spaces around it is the same title', async (context) => {
  const spaced = await startMcp({env: {MOCK_GUIDE: 'spaces'}})
  context.after(spaced.stop)
  await spaced.newKey()
  const {programmes} = await spaced.call('search_guide', {text: 'Quiz Night Live', limit: 50})
  assert.ok(programmes.length > 1)
  const {booked, code, message} = await spaced.call('record_programme', {title: 'Quiz Night Live'})
  assert.ok(booked, `${code} ${message}`)
  assert.equal(booked.title, 'Quiz Night Live')
})
