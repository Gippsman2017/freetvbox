import {test} from 'node:test'
import assert from 'node:assert/strict'
import {channelIndex, matchChannel, channelKey, guideMatch, uriPrefixesOf, uriOf}
  from '../src/fetch-channels.js'
import {CHANNELS, SERVICES, index} from './fetch-fixtures.js'

test('links a Fetch channel number through the Fetch scan to the same service', () => {
  assert.equal(matchChannel(index(), {lcn: 1, name: '10 HD'}).channel.uuid, 'c-ten')
  assert.equal(matchChannel(index(), {lcn: 9, name: '9'}).channel.uuid, 'c-nine-sd')
  assert.equal(matchChannel(index(), {lcn: 90, name: '9HD'}).by, 'service')
})

test('prefers the HD copy when Fetch named an HD channel but its number leads to the SD service', () => {
  const match = matchChannel(index(), {lcn: 1, name: '10 HD', preferHd: true})
  assert.equal(match.channel.uuid, 'c-ten-hd')
  assert.equal(match.by, 'name')
  assert.equal(matchChannel(index(), {lcn: 70, name: '7HD', preferHd: true}).by, 'service')
})

test('falls back to the TVHeadend channel number without the Fetch scan', () => {
  const withoutScan = channelIndex({channels: CHANNELS, services: SERVICES})
  const match = matchChannel(withoutScan, {lcn: 9, name: '9HD'})
  assert.equal(match.channel.uuid, 'c-nine-hd')
  assert.equal(match.by, 'number')
})

test('matches names without place names, HD copy first, then the lowest number', () => {
  const withoutScan = channelIndex({channels: CHANNELS, services: SERVICES})
  const nine = matchChannel(withoutScan, {name: '9HD'})
  assert.equal(nine.by, 'name')
  assert.deepEqual(nine.candidates.map((channel) => channel.number), [9, 90])
  assert.deepEqual(matchChannel(withoutScan, {name: '10 HD'}).candidates
    .map((channel) => channel.number), [10, 15])
  assert.equal(matchChannel(withoutScan, {lcn: 70, name: '7'}).channel.number, 70)
  assert.equal(matchChannel(withoutScan, {name: 'Nothing like it'}), null)
})

test('normalises channel names', () => {
  assert.equal(channelKey('9HD Sydney'), channelKey('9HD'))
  assert.equal(channelKey('ABCTV HD'), channelKey('ABC TV HD'))
  assert.equal(channelKey('Channel 9 Sydney'), '9')
  assert.notEqual(channelKey('10 HD +1'), channelKey('10 HD'))
})

test('guide match keeps tied copies and prefers HD over SD and +1', () => {
  const titles = new Set(['news', 'quiz', 'drama'])
  const guideTitles = new Map([
    ['c-ten', new Set(['news', 'quiz', 'drama'])],
    ['c-ten-hd', new Set(['news', 'quiz', 'drama'])],
    ['c-ten-plus', new Set(['news', 'quiz', 'drama'])],
    ['c-seven', new Set(['news', 'sport'])],
  ])
  const match = guideMatch({fetchTitles: titles, guideTitles, index: index()})
  assert.equal(match.channel.uuid, 'c-ten-hd')
  assert.deepEqual(match.candidates.map((channel) => channel.uuid),
    ['c-ten-hd', 'c-ten-plus', 'c-ten'])
  assert.equal(guideMatch({fetchTitles: new Set(['other']), guideTitles, index: index()}), null)
})

test('guide match refuses a channel that barely beats another network', () => {
  const titles = new Set(['news', 'quiz', 'drama', 'film', 'sport', 'cooking'])
  const guideTitles = new Map([
    ['c-ten', new Set(['news', 'quiz', 'drama', 'weather'])],
    ['c-seven', new Set(['news', 'film'])],
  ])
  assert.equal(guideMatch({fetchTitles: titles, guideTitles, index: index()}), null)
})

test('guide match ignores channels that share only a few titles', () => {
  const titles = new Set(Array.from({length: 20}, (_, i) => `show ${i}`))
  const guideTitles = new Map([['c-ten', new Set(['show 1', 'other'])]])
  assert.equal(guideMatch({fetchTitles: titles, guideTitles, index: index()}), null)
})

test('builds the TVHeadend episode ID from the channel guide prefix', () => {
  const prefixes = uriPrefixesOf([
    {channelUuid: 'a', episodeUri: 'crid://crid://sydney.ten.ten.au/1E1'},
    {channelUuid: 'a', episodeUri: 'crid://crid://sydney.ten.ten.au/1E2'},
    {channelUuid: 'b', episodeUri: 'crid://ZW1A003S00'},
    {channelUuid: 'c', episodeUri: ''},
  ])
  assert.equal(prefixes.get('a'), 'crid://crid://sydney.ten.ten.au/')
  assert.equal(prefixes.get('b'), 'crid://')
  assert.equal(prefixes.has('c'), false)
  assert.equal(uriOf({crid: '/MAAT1', channel: {uuid: 'a'}, uriPrefixes: prefixes}),
    'crid://crid://sydney.ten.ten.au/MAAT1')
  assert.equal(uriOf({crid: 'X', channel: {uuid: 'c'}, uriPrefixes: prefixes}), null)
  assert.equal(uriOf({crid: null, channel: {uuid: 'a'}, uriPrefixes: prefixes}), null)
})
