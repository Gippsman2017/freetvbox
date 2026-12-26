import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-scheduled-'))
const children = []
let base = ''
let token = ''
let tvheadend = ''
let freetvboxd = ''

const paired = (route, method = 'GET') => fetch(`${base}${route}`,
  {method, headers: {'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1'}})

const scheduled = async () => (await paired('/api/v1/scheduled')).json()

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  tvheadend = `http://127.0.0.1:${tvheadendPort}`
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

test('Scheduled lists a recording skipped for a clash with its mark', async () => {
  const {recordings, clashes} = await scheduled()
  const skipped = recordings.find((recording) => recording.clash_skipped)
  assert.equal(skipped.clash_skipped, true)
  assert.equal(skipped.clash, 0)
  assert.equal(clashes.length, 1)
  assert.deepEqual(clashes[0].networks.map((network) => network.skipped), [false, true])
})

test('Scheduled lists the recording priority with one-offs first', async () => {
  const {priority} = await scheduled()
  assert.deepEqual(priority.map((item) => item.title), ['One-off recordings', 'Harbour Patrol'])
})

test('a series moves above one-off recordings', async () => {
  const {priority} = await scheduled()
  const response = await paired(`/api/v1/priority/${priority[1].id}/up`, 'POST')
  assert.equal(response.status, 200)
  const moved = (await scheduled()).priority
  assert.deepEqual(moved.map((item) => item.title), ['Harbour Patrol', 'One-off recordings'])
})

test('a move past the top is refused', async () => {
  const {priority} = await scheduled()
  const response = await paired(`/api/v1/priority/${priority[0].id}/up`, 'POST')
  assert.equal(response.status, 409)
})

const mockUpcoming = async () => (await fetch(`${tvheadend}/mock/upcoming`)).json()

const postJson = (route, body) => fetch(`${base}${route}`, {method: 'POST',
  headers: {'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1',
    'Content-Type': 'application/json'}, body: JSON.stringify(body)})

const guideNow = async () => {
  const now = Math.floor(Date.now() / 1000)
  return (await paired(`/api/v1/guide?from=${now}&to=${now + 20 * 3600}`)).json()
}

test('the guide carries the default start and finish padding', async () => {
  const {padding} = await guideNow()
  assert.deepEqual(padding, {start_early: 2, finish_late: 10})
})

test('a one-off records with the chosen padding', async () => {
  const {events, now} = await guideNow()
  const later = events.find((event) => event.start > now + 3 * 3600 && !event.mark)
  const response = await postJson(`/api/v1/guide/events/${later.id}/record`,
    {start_early: 5, finish_late: 30})
  assert.equal(response.status, 200)
  const entry = (await mockUpcoming()).entries.find((item) => item.broadcast === later.id)
  assert.equal(entry.start_extra, 5)
  assert.equal(entry.stop_extra, 30)
})

test('a programme already on gets no start padding', async () => {
  const {events, now} = await guideNow()
  const airing = events.find((event) => event.start < now && event.stop > now + 600 && !event.mark)
  const response = await postJson(`/api/v1/guide/events/${airing.id}/record`,
    {start_early: 15, finish_late: 15})
  assert.equal(response.status, 200)
  const entry = (await mockUpcoming()).entries.find((item) => item.broadcast === airing.id)
  assert.equal(entry.start_extra, 0)
  assert.equal(entry.stop_extra, 15)
})

test('a show added by name is an any-channel rule with the default padding', async () => {
  const response = await postJson('/api/v1/watchlist', {title: '  Muster Dogs '})
  assert.equal(response.status, 200)
  const {series} = await scheduled()
  const rule = series.find((item) => item.title === 'Muster Dogs')
  assert.equal(rule.watch, true)
  assert.equal(rule.channel, 'Any channel')
  assert.equal(rule.start_early, 2)
  assert.equal(rule.finish_late, 10)
  assert.equal(rule.keep, -1)
  const again = await postJson('/api/v1/watchlist', {title: 'muster dogs'})
  assert.equal(again.status, 409)
})

test('a show name that is too short is refused', async () => {
  const response = await postJson('/api/v1/watchlist', {title: 'x'})
  assert.equal(response.status, 400)
})

test('series options save the padding and the episodes to keep', async () => {
  const {series} = await scheduled()
  const harbour = series.find((item) => item.title === 'Harbour Patrol')
  const response = await postJson(`/api/v1/series/${harbour.uuid}`,
    {start_early: 0, finish_late: 15, keep: 5})
  assert.equal(response.status, 200)
  const changed = (await scheduled()).series.find((item) => item.uuid === harbour.uuid)
  assert.equal(changed.start_early, 0)
  assert.equal(changed.finish_late, 15)
  assert.equal(changed.keep, 5)
  await postJson(`/api/v1/series/${harbour.uuid}`, {keep: -1})
  const reset = (await scheduled()).series.find((item) => item.uuid === harbour.uuid)
  assert.equal(reset.keep, -1)
  assert.equal(reset.finish_late, 15)
})

const finishedRecordings = async () => (await paired('/api/v1/recordings')).json()

test('a delete removes a finished recording', async () => {
  const {recordings} = await finishedRecordings()
  const kitchen = recordings.find((recording) => recording.title === 'Coastal Kitchen')
  const response = await paired(`/api/v1/recordings/${kitchen.uuid}`, 'DELETE')
  assert.equal(response.status, 200)
  const after = (await finishedRecordings()).recordings
  assert.equal(after.some((recording) => recording.uuid === kitchen.uuid), false)
  assert.equal((await paired(`/api/v1/recordings/${kitchen.uuid}`, 'DELETE')).status, 404)
})

test('a delete refuses a uuid that is not a finished recording', async () => {
  const {series} = await scheduled()
  const harbour = series.find((item) => item.title === 'Harbour Patrol')
  const response = await paired(`/api/v1/recordings/${harbour.uuid}`, 'DELETE')
  assert.equal(response.status, 404)
  const kept = (await scheduled()).series.some((item) => item.uuid === harbour.uuid)
  assert.equal(kept, true)
})

test('a series skips episodes already recorded until the choice is Off', async () => {
  const rule = await harbourRule()
  assert.equal(rule.skip_recorded, true)
  await postJson(`/api/v1/series/${rule.uuid}`, {keep: 5, skip_recorded: false})
  const off = await harbourRule()
  assert.equal(off.skip_recorded, false)
  assert.equal(off.keep, 5)
  await postJson(`/api/v1/series/${rule.uuid}`, {keep: 3})
  assert.equal((await harbourRule()).skip_recorded, false)
  await postJson(`/api/v1/series/${rule.uuid}`, {keep: -1, skip_recorded: true})
  assert.equal((await harbourRule()).skip_recorded, true)
})

test('Record on an episode the box skips records it once', async () => {
  const before = await scheduled()
  const episode = before.recordings.find((recording) => recording.series &&
    !recording.recording && recording.title === 'Harbour Patrol')
  await paired(`/api/v1/scheduled/${episode.uuid}/cancel`, 'POST')
  const {stopping} = await (await fetch(`${freetvboxd}/mock/stopping`)).json()
  assert.equal(stopping.at(-1), episode.uuid)
  const skipped = (await scheduled()).recordings
  assert.equal(skipped.some((recording) => recording.event_id === episode.event_id), false)
  const response = await postJson(`/api/v1/guide/events/${episode.event_id}/record`, {})
  assert.equal(response.status, 200)
  const again = (await scheduled()).recordings
    .filter((recording) => recording.event_id === episode.event_id)
  assert.equal(again.length, 1)
  assert.equal(again[0].series, '')
})

const harbourRule = async () => (await scheduled()).series.find((item) => item.title === 'Harbour Patrol')

test('pausing a series keeps the rule, lists it last and drops the episodes to come', async () => {
  const before = await harbourRule()
  assert.equal(before.paused, false)
  assert.ok(before.upcoming > 0)
  const response = await paired(`/api/v1/series/${before.uuid}/pause`, 'POST')
  assert.equal(response.status, 200)
  assert.deepEqual(await response.json(), {result: 'Series recording paused'})
  const after = await scheduled()
  const paused = after.series.find((item) => item.uuid === before.uuid)
  assert.equal(paused.paused, true)
  assert.equal(paused.upcoming, 0)
  assert.equal(after.series.at(-1).uuid, before.uuid)
  assert.equal(after.recordings.some((recording) => recording.series === before.uuid), false)
  assert.equal(after.series.filter((item) => item.paused).length, 1)
})

test('a paused series asks for no recordings from the Guide', async () => {
  const rule = await harbourRule()
  const mock = await mockUpcoming()
  assert.equal(mock.entries.some((entry) => entry.autorec === rule.uuid), false)
})

test('resuming a series schedules its episodes again', async () => {
  const paused = await harbourRule()
  const response = await paired(`/api/v1/series/${paused.uuid}/resume`, 'POST')
  assert.equal(response.status, 200)
  assert.deepEqual(await response.json(), {result: 'Series recording resumed'})
  const resumed = await harbourRule()
  assert.equal(resumed.paused, false)
  assert.ok(resumed.upcoming > 0)
})

test('pausing leaves an episode that is recording now and Stop still ends it', async () => {
  const rule = await harbourRule()
  const running = (await mockUpcoming()).entries.find((entry) => entry.autorec === rule.uuid)
  await fetch(`${tvheadend}/api/idnode/save`, {method: 'POST',
    headers: {'Content-Type': 'application/x-www-form-urlencoded'},
    body: new URLSearchParams({node: JSON.stringify({uuid: running.uuid,
      sched_status: 'recording'})})})
  await paired(`/api/v1/series/${rule.uuid}/pause`, 'POST')
  const entries = (await mockUpcoming()).entries
  const kept = entries.find((entry) => entry.uuid === running.uuid)
  assert.equal(kept.sched_status, 'recording')
  assert.equal(kept.autorec, '')
  assert.equal(entries.filter((entry) => entry.autorec === rule.uuid).length, 0)
  assert.equal((await harbourRule()).upcoming, 0)
  await paired(`/api/v1/series/${rule.uuid}/resume`, 'POST')
})

test('a pause or resume of an unknown series is refused', async () => {
  const unknown = 'f'.repeat(32)
  assert.equal((await paired(`/api/v1/series/${unknown}/pause`, 'POST')).status, 404)
  assert.equal((await paired(`/api/v1/series/${unknown}/resume`, 'POST')).status, 404)
  assert.equal((await paired('/api/v1/series/not-a-uuid/pause', 'POST')).status, 404)
})

test('Record series on a paused programme resumes the rule', async () => {
  const rule = await harbourRule()
  await paired(`/api/v1/series/${rule.uuid}/pause`, 'POST')
  const {events, channels} = await guideNow()
  const channel = channels.find((candidate) => candidate.name === rule.channel)
  const harbour = events.find((event) => event.title === 'Harbour Patrol' &&
    event.channel === channel.uuid)
  const response = await postJson(`/api/v1/guide/events/${harbour.id}/record-series`, {})
  assert.equal(response.status, 200)
  assert.deepEqual(await response.json(), {result: 'Series recording resumed'})
  assert.equal((await harbourRule()).paused, false)
})

const mockGet = async (route) => (await fetch(`${tvheadend}${route}`)).json()

const laterFree = async (title) => {
  const {events, now} = await guideNow()
  return events.find((event) => event.start > now + 3 * 3600 && !event.mark &&
    (title ? event.title === title : !['Harbour Patrol', 'Bluey'].includes(event.title)))
}

const bookOnce = async (title) => {
  const event = await laterFree(title)
  assert.equal((await postJson(`/api/v1/guide/events/${event.id}/record`, {})).status, 200)
  const entry = (await mockUpcoming()).entries.find((item) => item.broadcast === event.id)
  return {event, entry}
}

const cancelRoutes = [
  ['Guide', ({event}) => `/api/v1/guide/events/${event.id}/cancel`],
  ['Scheduled', ({entry}) => `/api/v1/scheduled/${entry.uuid}/cancel`],
]

for (const [page, routeOf] of cancelRoutes) {
  test(`${page}: cancel removes a one-off recording and TVHeadend stays up`, async () => {
    const booked = await bookOnce()
    const response = await paired(routeOf(booked), 'POST')
    assert.equal(response.status, 200)
    assert.deepEqual(await response.json(), {result: 'Recording cancelled'})
    const left = (await mockUpcoming()).entries.some((item) => item.uuid === booked.entry.uuid)
    assert.equal(left, false)
    const {stopping} = await (await fetch(`${freetvboxd}/mock/stopping`)).json()
    assert.equal(stopping.at(-1), booked.entry.uuid)
  })

  test(`${page}: a recording that starts during the cancel keeps its file`, async () => {
    for (const path of ['/api/idnode/save', '/api/idnode/delete']) {
      const booked = await bookOnce()
      await mockGet(`/mock/start-before?path=${path}`)
      assert.equal((await paired(routeOf(booked), 'POST')).status, 200)
      await mockGet('/mock/start-before')
      const upcoming = (await mockUpcoming()).entries
      assert.equal(upcoming.some((item) => item.uuid === booked.entry.uuid), false)
      const kept = (await mockGet('/api/dvr/entry/grid_finished')).entries
        .some((item) => item.uuid === booked.entry.uuid)
      assert.equal(kept, path === '/api/idnode/save')
    }
  })

  test(`${page}: a series does not book a cancelled one-off again`, async () => {
    const rules = (await mockGet('/api/dvr/autorec/grid')).entries
    await mockGet('/mock/rules?set=[]')
    const booked = await bookOnce()
    const rule = {uuid: 'a'.repeat(32), enabled: true, name: booked.event.title, channel: '',
      title: `^${booked.event.title}( ?[-:(].*)?$`, comment: 'freetvbox'}
    await mockGet(`/mock/rules?set=${encodeURIComponent(JSON.stringify([rule]))}`)
    assert.equal((await paired(routeOf(booked), 'POST')).status, 200)
    const held = (await mockGet('/mock/reschedule')).entries
      .filter((item) => item.broadcast === booked.event.id)
    assert.deepEqual(held.map(({uuid, enabled}) => ({uuid, enabled})),
      [{uuid: booked.entry.uuid, enabled: false}])
    const shown = (await scheduled()).recordings
    assert.equal(shown.some((item) => item.event_id === booked.event.id), false)
    await mockGet(`/mock/rules?set=${encodeURIComponent(JSON.stringify(rules))}`)
  })
}

const boxGet = async (route) => (await fetch(`${freetvboxd}${route}`)).json()

const skipForClash = async (title) => {
  const booked = await bookOnce(title)
  await boxGet(`/mock/skip-for-clash?uuid=${booked.entry.uuid}`)
  const listed = (await scheduled()).recordings.find((item) => item.uuid === booked.entry.uuid)
  assert.equal(listed.clash_skipped, true)
  return booked
}

const entriesAfterTheClash = async ({event}) => (await boxGet('/mock/end-clash')).entries
  .filter((item) => item.broadcast === event.id)

for (const [page, routeOf] of cancelRoutes) {
  test(`${page}: cancel removes a one-off that a clash skipped, and it never records`, async () => {
    const booked = await skipForClash()
    const response = await paired(routeOf(booked), 'POST')
    assert.equal(response.status, 200)
    assert.deepEqual(await response.json(), {result: 'Recording cancelled'})
    assert.equal((await boxGet('/mock/stopping')).stopping.at(-1), booked.entry.uuid)
    const shown = (await scheduled()).recordings
    assert.equal(shown.some((item) => item.uuid === booked.entry.uuid), false)
    assert.deepEqual(await entriesAfterTheClash(booked), [])
    assert.equal((await paired(routeOf(booked), 'POST')).status, 404)
  })

  test(`${page}: a skipped one-off that a series wants stays off when the clash goes`, async () => {
    const rules = (await mockGet('/api/dvr/autorec/grid')).entries
    await mockGet('/mock/rules?set=[]')
    const booked = await skipForClash()
    const rule = {uuid: 'b'.repeat(32), enabled: true, name: booked.event.title, channel: '',
      title: `^${booked.event.title}( ?[-:(].*)?$`, comment: 'freetvbox'}
    await mockGet(`/mock/rules?set=${encodeURIComponent(JSON.stringify([rule]))}`)
    assert.equal((await paired(routeOf(booked), 'POST')).status, 200)
    const shown = (await scheduled()).recordings
    assert.equal(shown.some((item) => item.uuid === booked.entry.uuid), false)
    assert.deepEqual((await entriesAfterTheClash(booked)).map((item) => item.enabled), [false])
    assert.equal((await paired(routeOf(booked), 'POST')).status, 404)
    await mockGet(`/mock/rules?set=${encodeURIComponent(JSON.stringify(rules))}`)
  })

  test(`${page}: an episode that a clash skipped can be skipped for good`, async () => {
    const entry = (await mockUpcoming()).entries.find((item) => item.autorec && item.enabled &&
      item.sched_status !== 'recording' && item.start > Date.now() / 1000)
    await boxGet(`/mock/skip-for-clash?uuid=${entry.uuid}`)
    const response = await paired(routeOf({entry, event: {id: entry.broadcast}}), 'POST')
    assert.deepEqual(await response.json(), {result: page === 'Guide' ? 'Recording cancelled'
        : 'Episode skipped'})
    const after = (await boxGet('/mock/end-clash')).entries.find((item) => item.uuid === entry.uuid)
    assert.equal(after.enabled, false)
  })
}

const cancelSkipped = (booked) => paired(cancelRoutes[1][1](booked), 'POST')

test('Scheduled: a skipped recording keeps its extra time, and stays when the box refuses', async () => {
  const booked = await skipForClash()
  const route = `/api/v1/scheduled/${booked.entry.uuid}`
  assert.equal((await postJson(route, {start_early: 5, finish_late: 30})).status, 404)
  await boxGet('/mock/stopping?refuse=1')
  for (const [, routeOf] of cancelRoutes) {
    assert.equal((await paired(routeOf(booked), 'POST')).status, 502)
  }
  await boxGet('/mock/stopping')
  const [kept] = await entriesAfterTheClash(booked)
  assert.equal(kept.enabled, true)
  assert.equal(kept.stop_extra, booked.entry.stop_extra)
  assert.equal((await cancelSkipped(booked)).status, 200)
})

test('Guide: a programme that a clash skipped has no mark, and Record books it once', async () => {
  const booked = await skipForClash()
  const shown = (await guideNow()).events.find((event) => event.id === booked.event.id)
  assert.equal(shown.mark, undefined)
  assert.equal((await postJson(`/api/v1/guide/events/${booked.event.id}/record`, {})).status, 200)
  const entries = await entriesAfterTheClash(booked)
  assert.deepEqual(entries.map((item) => item.enabled), [true])
  assert.notEqual(entries[0].uuid, booked.entry.uuid)
})

test('Scheduled: an entry that is off with no clash mark is not cancelled', async () => {
  const booked = await skipForClash()
  await boxGet(`/schedule/stopping?uuid=${booked.entry.uuid}`)
  for (const [, routeOf] of cancelRoutes) {
    assert.equal((await paired(routeOf(booked), 'POST')).status, 404)
  }
})

test('Scheduled: a recording that already runs is refused and goes on', async () => {
  const running = (await mockUpcoming()).entries.find((entry) =>
    entry.sched_status === 'recording' && entry.enabled)
  const response = await paired(`/api/v1/scheduled/${running.uuid}/cancel`, 'POST')
  assert.equal(response.status, 409)
  assert.ok((await mockUpcoming()).entries.some((entry) => entry.uuid === running.uuid))
})

test('Guide: a cancel of a running recording stops it and keeps its file', async () => {
  const running = (await mockUpcoming()).entries.find((entry) =>
    entry.sched_status === 'recording' && entry.enabled && entry.broadcast)
  const response = await paired(`/api/v1/guide/events/${running.broadcast}/cancel`, 'POST')
  assert.deepEqual(await response.json(), {result: 'Recording stopped'})
  const kept = (await mockGet('/api/dvr/entry/grid_finished')).entries
  assert.ok(kept.some((entry) => entry.uuid === running.uuid))
})

const hideChannels = (uuids) => fetch(`${freetvboxd}/mock/hide?uuids=${uuids.join(',')}`)

test('the guide marks the channels freetvboxd lists as hidden', async () => {
  const {channels} = await guideNow()
  assert.ok(channels.length > 2)
  assert.ok(channels.every((channel) => channel.hidden === false))
  await hideChannels([channels[1].uuid, channels[2].uuid])
  const marked = (await guideNow()).channels
  assert.deepEqual(marked.filter((channel) => channel.hidden).map((channel) => channel.uuid),
    [channels[1].uuid, channels[2].uuid])
  assert.equal(marked.length, channels.length)
  await hideChannels([])
  assert.ok((await guideNow()).channels.every((channel) => channel.hidden === false))
})

test('Guide: Cancel series works from an episode that a clash skipped', async () => {
  const rule = await harbourRule()
  const entry = (await mockUpcoming()).entries.find((item) => item.autorec === rule.uuid &&
    item.enabled && item.sched_status !== 'recording')
  await boxGet(`/mock/skip-for-clash?uuid=${entry.uuid}`)
  const response = await paired(`/api/v1/guide/events/${entry.broadcast}/cancel-series`, 'POST')
  assert.deepEqual(await response.json(), {result: 'Series recording cancelled'})
  assert.equal(await harbourRule(), undefined)
  await boxGet('/mock/end-clash')
})
