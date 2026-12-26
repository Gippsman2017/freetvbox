import {test} from 'node:test'
import assert from 'node:assert/strict'
import {channelNames, showProgress} from '../src/search-progress.js'
import {scanUntilDone} from '../src/tvheadend.js'

const muxes = [{uuid: 'a', iptv_url: 'http://127.0.0.1:9990/mux/226500000'},
  {uuid: 'b', iptv_url: 'http://127.0.0.1:9990/mux/536500000'}]

const services = [{multiplex_uuid: 'a', svcname: 'ABC TV'}, {multiplex_uuid: 'a', svcname: ''},
  {multiplex_uuid: 'a', svcname: 'ABC TV'}, {multiplex_uuid: 'a', svcname: 'Pay', encrypted: true},
  {multiplex_uuid: 'b', svcname: 'SBS ONE'}, {multiplex_uuid: 'other', svcname: 'Not ours'}]

const textOf = (event) => {
  const lines = []
  showProgress({ui: {info: (text) => lines.push(text)}, event})
  return lines[0]
}

test('names come once each, without weak frequencies, empty names and pay channels', () => {
  assert.deepEqual(channelNames({services, muxes}), ['ABC TV', 'SBS ONE'])
  assert.deepEqual(channelNames({services, muxes, weakFrequencies: [536500000]}), ['ABC TV'])
})

test('the search line names the frequencies and the signals', () => {
  assert.equal(textOf({kind: 'signal-search', stage: 'first', checked: 4, total: 32, found: 3,
    frequencies: [205625000, 212500000]}),
  'Checking 205.625 and 212.5 MHz (4 of 32 done). Signal on 3 so far.')
})

test('a long list of new channels is cut to six names', () => {
  const added = ['A', 'B', 'C', 'D', 'E', 'F', 'G', 'H']
  assert.equal(textOf({kind: 'channels', done: 1, total: 5, channels: added, added}),
    '1 of 5 frequencies read, 8 channels so far. New: A, B, C, D, E, F and 2 more.')
})

test('a ui with progress gets the numbers and the words', () => {
  const events = []
  showProgress({ui: {progress: (event) => events.push(event)}, event: {kind: 'channels', done: 0,
    total: 5, channels: [], added: []}})
  assert.deepEqual(events, [{kind: 'channels', done: 0, total: 5, channels: [], added: [],
    text: '0 of 5 frequencies read, 0 channels so far.'}])
})

const scanWith = async (serviceGrid) => {
  let polls = 0
  const events = []
  const client = {call: async (path) => {
    if (path.startsWith('mpegts/service/grid')) return serviceGrid(polls)
    polls += 1
    return {entries: muxes.map((mux, at) => ({...mux, network_uuid: 'net', enabled: 1,
      scan_result: 1, scan_state: polls > at * 2 + 1 ? 0 : 1}))}
  }}
  const scanned = await scanUntilDone({client, networkUuid: 'net', pollMs: 1,
    onProgress: (event) => events.push(event)})
  return {scanned, events}
}

test('channel names turn up during the scan, each one once as new', async () => {
  const {events} = await scanWith((polls) => ({entries: polls > 2 ? services : services.slice(0, 1)}))
  assert.deepEqual(events.flatMap(({added}) => added), ['ABC TV', 'SBS ONE'])
  assert.deepEqual(events.at(-1).channels, ['ABC TV', 'SBS ONE'])
  assert.deepEqual([events.at(-1).done, events.at(-1).total], [2, 2])
})

test('a failed list of names does not stop the scan', async () => {
  const {scanned, events} = await scanWith(() => { throw new Error('HTTP 500') })
  assert.equal(scanned.length, 2)
  assert.equal(events.at(-1).done, 2)
})
