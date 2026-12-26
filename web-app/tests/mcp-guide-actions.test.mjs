import {after, afterEach, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {assertOnlyAllowed} from './mcp-allowed.mjs'
import {startMcp} from './mcp-client.mjs'

const HOUR = 3600
const LATER = 3 * 24 * HOUR
const RADIO_STATIONS = ['triple j', 'triple j Unearthed', 'Double J']
let mcp

const now = () => Math.floor(Date.now() / 1000)
const setEvent = (id, set) => mcp.json(`${mcp.recorder}/mock/event?id=${id}&set=${
  encodeURIComponent(JSON.stringify(set))}`)
const eventsNamed = async (title) => (await mcp.json(
  `${mcp.recorder}/api/epg/events/grid?limit=5000&title=${encodeURIComponent(title)}`)).entries
const localText = (seconds) => {
  const date = new Date(seconds * 1000)
  const two = (number) => String(number).padStart(2, '0')
  return `${date.getFullYear()}-${two(date.getMonth() + 1)}-${two(date.getDate())}T${
    two(date.getHours())}:${two(date.getMinutes())}`
}

before(async () => { mcp = await startMcp() })
beforeEach(async () => { await mcp.newKey() })
afterEach(() => mcp.json(`${mcp.box}/mock/by-time`, {}))
after(() => mcp?.stop())

const renameLater = async (count, titles) => {
  const events = (await eventsNamed('Quiz Night Live')).filter(({start, channelName}) =>
    start > now() + LATER && !RADIO_STATIONS.includes(channelName))
  const chosen = events.slice(0, count)
  for (const [index, event] of chosen.entries()) await setEvent(event.eventId, titles(index, event))
  return chosen
}

test('whats_on lists now and next, pages through all channels and keeps the order', async () => {
  const seen = []
  let cursor
  do {
    const page = await mcp.call('whats_on', {kind: 'all', limit: 5, ...(cursor && {cursor})})
    assert.ok(page.channels.length <= 5)
    seen.push(...page.channels.map(({number}) => number))
    assert.equal(page.total, 17)
    cursor = page.next_cursor
  } while (cursor)
  assert.equal(new Set(seen).size, 17)
  assert.deepEqual(seen, [...seen].sort((a, b) => a - b))
  const {channels: [first]} = await mcp.call('whats_on')
  assert.ok(Date.parse(first.now.start.local) <= Date.now())
  assert.ok(Date.parse(first.next.start.local) > Date.now())
  assert.match(first.now.programme_id, /^[0-9a-f]{32}:\d+$/)
  const everything = await mcp.call('whats_on')
  assert.ok(everything.next_cursor || everything.channels.length === 14)
})

test('whats_on by kind, favourites, hidden channels, time and channel', async () => {
  const radio = await mcp.call('whats_on', {kind: 'radio'})
  assert.deepEqual(radio.channels.map(({name}) => name), ['triple j', 'triple j Unearthed',
    'Double J'])
  const favourites = await mcp.call('whats_on', {favourites_only: true})
  assert.deepEqual(favourites.channels.map(({number}) => number), [2, 9])
  const hidden = favourites.channels[0].channel
  await mcp.json(`${mcp.box}/mock/hide?uuids=${hidden}`)
  assert.equal((await mcp.call('whats_on')).total, 13)
  assert.equal((await mcp.call('whats_on', {include_hidden: true})).total, 14)
  await mcp.json(`${mcp.box}/mock/hide?uuids=`)
  const tomorrow = await mcp.call('whats_on', {at: 'tomorrow', limit: 1})
  assert.match(tomorrow.at.local, /T18:00:00/)
  const day = await mcp.call('whats_on', {channel: 'ABC News', hours: 6, at: 'now'})
  assert.equal(day.channel.number, 24)
  assert.ok(day.programmes.length >= 4)
  assert.ok(Date.parse(day.programmes.at(-1).start.local) < Date.now() + 6 * HOUR * 1000)
})

test('whats_on refuses what does not fit', async () => {
  const code = async (input) => (await mcp.call('whats_on', input)).code
  assert.equal(await code({at: localText(now() + 10 * 24 * HOUR)}), 'outside_guide')
  assert.equal(await code({at: localText(now() - 25 * HOUR)}), 'outside_guide')
  assert.equal(await code({at: 'soon'}), 'bad_input')
  assert.equal(await code({hours: 3}), 'bad_input')
  assert.equal(await code({cursor: '5-00000000'}), 'bad_input')
  await mcp.setAgents('clock_set=0')
  assert.equal(await code({}), 'clock_not_set')
  await mcp.setAgents('clock_set=1')
  await mcp.fixRecorder({path: '/api/channel/grid', status: 500})
  assert.equal(await code({}), 'recorder_silent')
  assert.equal(await code({channel: 'ABC'}), 'recorder_silent')
  await mcp.fixRecorder({path: '/api/channel/grid'})
})

test('search_guide finds, filters and describes', async () => {
  const found = await mcp.call('search_guide', {text: 'harbour', channel: '7', limit: 3})
  assert.ok(found.programmes.length && found.channel.number === 7)
  assert.ok(found.programmes.every(({channel_name: name}) => name === '7 Sydney'))
  const none = await mcp.call('search_guide', {text: 'zebra crossing'})
  assert.deepEqual([none.programmes, none.total], [[], 0])
  assert.match(none.note, /when_shown/)
  const {programmes: [one]} = await mcp.call('search_guide',
    {programme_id: found.programmes[0].programme_id})
  assert.match(one.description, /shown in full/)
  assert.match(one.episode, /^S2 E/)
  const from = localText(now() + HOUR)
  const to = localText(now() + 5 * HOUR)
  const {programmes} = await mcp.call('search_guide', {text: 'evening', from, to, limit: 50})
  assert.ok(programmes.length)
  assert.ok(programmes.every(({start, stop}) => Date.parse(start.local) < Date.parse(to) &&
    Date.parse(stop.local) > Date.parse(from)))
})

test('search_guide refuses what does not fit', async () => {
  const code = async (input) => (await mcp.call('search_guide', input)).code
  assert.equal(await code({}), 'bad_input')
  assert.equal(await code({text: 'x'}), 'bad_input')
  assert.equal(await code({text: 'news', programme_id: 'x'}), 'bad_input')
  assert.equal(await code({programme_id: 'x'}), 'bad_input')
  assert.equal(await code({programme_id: `${'a'.repeat(32)}:${now()}`}), 'programme_moved')
  assert.equal(await code({programme_id: `${'a'.repeat(32)}:99999999999`}), 'programme_moved')
  assert.equal(await code({text: 'news', from: 'tomorrow', to: 'now'}), 'bad_input')
  assert.equal(await code({text: '100% (.*) \\ "é" 📺 𝕏'}), undefined)
})

test('record_programme books the next showing by title, in HD, and only once', async () => {
  const events = (await eventsNamed('Backyard Builders')).filter(({start}) => start > now() + LATER)
  const [sd] = events.filter(({channelName}) => channelName === 'ABC TV')
  const [hd] = events.filter(({channelName}) => channelName === 'ABC TV HD')
  const start = now() + LATER
  for (const event of [sd, hd]) {
    await setEvent(event.eventId, {title: 'Tide Pool Tales', start, stop: start + HOUR})
  }
  const booked = await mcp.call('record_programme', {title: 'tide pool TALES', finish_late: 30})
  assert.equal(booked.booked.channel_name, 'ABC TV HD')
  assert.equal(booked.booked.finish_late, 30)
  assert.match(booked.booked.booking_id, /^one:[0-9a-f]{32}$/)
  assert.ok(!booked.already_booked && !booked.already_started)
  const again = await mcp.call('record_programme', {title: 'Tide Pool Tales'})
  assert.equal(again.already_booked, true)
  assert.equal(again.booked.booking_id, booked.booked.booking_id)
  const {programmes} = await mcp.call('search_guide', {text: 'Tide Pool'})
  assert.equal(programmes.find(({channel_name: name}) => name === 'ABC TV HD').booked, 'scheduled')
  const series = await mcp.call('record_programme',
    {programme_id: programmes[0].programme_id, scope: 'series'})
  assert.match(series.booked.booking_id, /^series:[0-9a-f]{32}$/)
  assert.equal((await mcp.call('record_programme',
    {programme_id: programmes[0].programme_id, scope: 'series'})).already_booked, true)
})

test('record_programme with a title of two shows books nothing', async () => {
  await renameLater(2, (index) => ({title: `Lantern ${['Street', 'Road'][index]}`}))
  const before = await mcp.call('list_bookings')
  const {code, choices} = await mcp.call('record_programme', {title: 'Lantern'})
  assert.equal(code, 'title_unclear')
  assert.deepEqual(choices.map(({title}) => title).sort(), ['Lantern Road', 'Lantern Street'])
  assert.ok(choices.every(({programme_id: id, channel_name: name}) => id && name))
  assert.equal((await mcp.call('list_bookings')).total, before.total)
})

test('record_programme never books radio, and finds the TV showing of the same title', async () => {
  const start = now() + LATER
  const {entries} = await mcp.json(`${mcp.recorder}/api/epg/events/grid?limit=5000`)
  const later = entries.filter((event) => event.start > start)
  const onRadio = later.find(({channelName}) => channelName === 'triple j')
  const onTv = later.find(({channelName}) => channelName === 'ABC TV')
  await setEvent(onRadio.eventId, {title: 'Test Cricket', start, stop: start + HOUR})
  const before = (await mcp.call('list_bookings')).total
  assert.equal((await mcp.call('record_programme', {title: 'Test Cricket'})).code, 'not_in_guide')
  for (const input of [{title: 'Test Cricket', channel: 'triple j'},
    ...['once', 'series'].map((scope) =>
      ({programme_id: `${onRadio.channelUuid}:${start}`, scope}))]) {
    const {code, message} = await mcp.call('record_programme', input)
    assert.equal(code, 'bad_input')
    assert.match(message, /does not record radio/)
  }
  assert.equal((await mcp.call('list_bookings')).total, before)
  await setEvent(onTv.eventId, {title: 'Test Cricket', start: start + HOUR,
    stop: start + 2 * HOUR})
  const {booked} = await mcp.call('record_programme', {title: 'Test Cricket'})
  assert.equal(booked.channel_name, 'ABC TV')
})

test('record_programme when it is on now, over, or not in the guide', async () => {
  const [event] = await renameLater(1, () => ({title: 'Comet Night', start: now() - 600,
    stop: now() + 600}))
  const booked = await mcp.call('record_programme', {title: 'Comet Night'})
  assert.equal(booked.already_started, true)
  await setEvent(event.eventId, {start: now() - 1200, stop: now() - 600})
  const id = `${event.channelUuid}:${now() - 1200}`
  await setEvent(event.eventId, {start: now() - 1200, stop: now() - 1})
  assert.ok(['already_aired', 'programme_moved'].includes(
    (await mcp.call('record_programme', {programme_id: id})).code))
  assert.equal((await mcp.call('record_programme', {title: 'Zebra Crossing'})).code, 'not_in_guide')
  const waits = await mcp.call('record_programme', {title: 'Zebra Crossing', scope: 'when_shown'})
  assert.match(waits.booked.booking_id, /^series:/)
  assert.equal((await mcp.call('record_programme',
    {title: 'Zebra Crossing', scope: 'when_shown'})).already_booked, true)
})

test('a paused show is recorded again, not listed twice', async () => {
  const input = {title: 'Lyrebird Lane', scope: 'when_shown'}
  const {booked} = await mcp.call('record_programme', input)
  await mcp.call('change_booking', {booking_id: booked.booking_id, change: 'pause'})
  const again = await mcp.call('record_programme', input)
  const {series} = await mcp.call('list_bookings', {show: 'series', text: 'Lyrebird Lane'})
  assert.deepEqual(series.map(({booking_id: id, paused}) => [id, Boolean(paused)]),
    [[booked.booking_id, false]])
  assert.equal(again.booked.booking_id, booked.booking_id)
})

test('record_programme names a clash and refuses wrong fields', async () => {
  await renameLater(1, () => ({title: 'Clash Course'}))
  const skips = [{uuid: 'b'.repeat(32), title: 'Desert Wings', network: 'Seven'},
    {uuid: 'new', title: 'x', network: 'Nine'}]
  await mcp.json(`${mcp.box}/mock/by-time`, {check: {clash: {networks: 5, tuners: 4, skips}}})
  const {clash} = await mcp.call('record_programme', {title: 'Clash Course'})
  assert.deepEqual(clash.skips.map(({title}) => title), ['Desert Wings', 'Clash Course'])
  assert.equal(clash.skips[1].this_booking, true)
  await mcp.json(`${mcp.box}/mock/by-time`, {})
  for (const input of [{}, {title: 'a b', programme_id: 'x'}, {scope: 'when_shown',
    programme_id: 'x'}, {programme_id: 'x', channel: '2'}, {title: 'ab', scope: 'always'},
  {title: 'ab', start_early: 61}, {title: 'ab', scope: 'when_shown', channel: '2'}]) {
    assert.equal((await mcp.call('record_programme', input)).code, 'bad_input')
  }
})

test('the 21st booking in an hour has to wait', async () => {
  const input = {title: 'Zebra Crossing', scope: 'when_shown'}
  assert.equal((await mcp.call('record_programme', {title: 'Yak Racing'})).code, 'not_in_guide')
  for (let count = 0; count < 20; count++) {
    assert.ok((await mcp.call('record_programme', input)).booked)
  }
  const slow = await mcp.call('record_programme', input)
  assert.equal(slow.code, 'slow_down')
  assert.ok(slow.wait_seconds > 3000)
})

const spanAt = (hours, length = 2) => {
  const start = Math.ceil(now() / HOUR) * HOUR + hours * HOUR
  return {start: localText(start), end: localText(start + length * HOUR)}
}

test('record_time_span books a channel between two times, from any zone', async () => {
  const {start, end} = spanAt(30)
  const zoned = new Date(Date.parse(start)).toISOString()
  const booked = await mcp.call('record_time_span', {channel: '9', start: zoned, end,
    name: 'Carols & "Candles"'})
  assert.equal(booked.channel.number, 9)
  assert.equal(booked.booked.title, 'Carols & "Candles"')
  assert.equal(Date.parse(booked.booked.start.local), Date.parse(start))
  assert.ok(booked.needed_gb && booked.free_gb && booked.programmes_in_span)
  const {recordings} = await mcp.call('list_bookings', {show: 'recordings', text: 'carols'})
  assert.deepEqual([recordings[0].by_time, recordings.length], [true, 1])
})

test('record_time_span asks first when it stops other recordings', async () => {
  const uuid = 'c'.repeat(32)
  const input = {channel: '9', ...spanAt(40)}
  await mcp.json(`${mcp.box}/mock/by-time`, {check: {clash: {networks: 5, tuners: 4,
    skips: [{uuid, title: 'Desert Wings', network: 'Seven'}]}}})
  const refused = await mcp.call('record_time_span', input)
  assert.equal(refused.code, 'clash')
  assert.deepEqual(refused.choices, [{id: uuid, title: 'Desert Wings', network: 'Seven'}])
  assert.equal((await mcp.call('record_time_span', {...input, accept_skips: ['x']})).code, 'clash')
  assert.ok((await mcp.call('record_time_span', {...input, accept_skips: [uuid]})).booked)
  await mcp.json(`${mcp.box}/mock/by-time`,
    {check: {disk: {needed_gb: 9, free_gb: 2, fits: false}}})
  const full = await mcp.call('record_time_span', input)
  assert.deepEqual([full.code, full.message],
    ['disk_full', 'Not enough space: needs 9 GB, 2 GB is free.'])
  await mcp.json(`${mcp.box}/mock/by-time`, {clock_set: false})
  assert.equal((await mcp.call('record_time_span', input)).code, 'clock_not_set')
  await mcp.json(`${mcp.box}/mock/by-time`, {})
})

test('record_time_span refuses times and channels that do not fit', async () => {
  const code = async (input) => (await mcp.call('record_time_span',
    {channel: '9', ...spanAt(5), ...input})).code
  assert.equal(await code(spanAt(5, 13)), 'too_long')
  assert.equal(await code(spanAt(-9, 2)), 'time_passed')
  assert.equal(await code({end: spanAt(4).start}), 'bad_input')
  assert.equal(await code(spanAt(24 * 15)), 'bad_input')
  assert.equal(await code({channel: 'triple j'}), 'bad_input')
  assert.equal(await code({channel: 'nowhere'}), 'no_channel')
  assert.equal(await code({start: '2026-13-01T00:00'}), 'bad_input')
  assert.equal(await code({name: 'x'.repeat(61)}), 'bad_input')
})

test('set_reminder is set once, removed, and refused after the start', async () => {
  const {programmes} = await mcp.call('whats_on', {channel: '3', hours: 8})
  const next = programmes.at(-1).programme_id
  const set = await mcp.call('set_reminder', {programme_id: next})
  assert.deepEqual([set.reminder, set.already_set], [true, undefined])
  assert.equal((await mcp.call('set_reminder', {programme_id: next})).already_set, true)
  assert.equal((await mcp.call('set_reminder', {programme_id: next, on: false})).reminder, false)
  assert.equal((await mcp.call('set_reminder', {programme_id: next, on: false})).reminder, false)
  const {reminders} = await mcp.json(`${mcp.box}/reminders`)
  assert.deepEqual(reminders, [])
  assert.equal((await mcp.call('set_reminder',
    {programme_id: programmes[0].programme_id})).code, 'already_started')
  assert.equal((await mcp.call('set_reminder', {programme_id: 'x'})).code, 'bad_input')
})

test('the calls of these actions stay on the list of allowed routes', () => assertOnlyAllowed(mcp))
