import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {startMcp} from './mcp-client.mjs'

const HD = 'hd'
const SD = 'sd'
const SYDNEY = [
  [1, '10', HD], [10, '10 HD', HD], [11, '10 Comedy', SD], [12, '10 drama', SD],
  [13, 'Nickelodeon', SD], [2, 'ABC TV', SD], [20, 'ABCTV HD', HD],
  [22, 'ABC Kids/ABC Family', SD], [23, 'ABC Entertains', SD], [24, 'ABC NEWS', SD],
  [3, 'SBS ONE', SD], [30, 'SBS ONE HD', HD], [31, 'SBS2', HD], [32, 'SBS World Movies', HD],
  [33, 'SBS Food', SD], [34, 'NITV', SD], [7, '7 Sydney', SD], [70, '7HD Sydney', HD],
  [72, '7two Sydney', SD], [74, '7mate Sydney', SD], [76, '7flix Sydney', SD],
  [9, '9 Sydney', SD], [90, '9HD Sydney', HD], [92, '9GemHD Sydney', HD],
  [93, '9Go!HD Sydney', HD], [94, '9LifeHD Sydney', HD], [96, '9Rush Sydney', SD],
  [28, 'triple j', 'radio'], [29, 'triple j Unearthed', 'radio'], [200, 'Double J', 'radio'],
]
const ASKED = [['ABC', 2, 20], ['abc tv', 2, 2], ['SBS', 3, 30], ['SBS One', 3, 3],
  ['Seven', 7, 70], ['Channel 7', 7, 70], ['channel seven', 7, 70], ['Nine', 9, 90],
  ['Channel 9', 9, 90], ['channel nine', 9, 90], ['Ten', 10, 10], ['Channel Ten', 10, 10]]
let mcp

const setChannels = async (list) => {
  const {entries} = await mcp.json(`${mcp.recorder}/api/channeltag/grid`)
  const tag = (name) => entries.find((entry) => entry.name === name).uuid
  const tags = {hd: [tag('TV channels'), tag('HDTV')], sd: [tag('TV channels'), tag('SDTV')],
    radio: [tag('Radio channels')]}
  await mcp.fixRecorder({path: '/api/channel/grid', status: 200, body: {
    entries: list.map(([number, name, kind], index) => ({number, name, enabled: true,
      uuid: String(index + 1).padStart(32, 'a'), tags: tags[kind]}))}})
}

const setFilter = (filter) => fetch(`${mcp.box}/settings`,
  {method: 'PATCH', body: JSON.stringify({channel_filter: filter})})

const taken = async (channel) => {
  const answer = await mcp.call('whats_on', {channel})
  return answer.failed ? answer.code : answer.channel.number
}

before(async () => {
  mcp = await startMcp()
  await setChannels(SYDNEY)
})
beforeEach(async () => {
  await mcp.newKey()
  await setFilter('all')
})
after(() => mcp?.stop())

test('the words that people say take the main channel of the network', async () => {
  for (const [words, number] of ASKED) assert.equal(await taken(words), number, words)
})

test('with HD channels as the choice on the TV, the words take the HD channel', async () => {
  await setFilter('hd')
  for (const [words, , number] of ASKED) assert.equal(await taken(words), number, words)
})

test('a number and a full name always win', async () => {
  await setFilter('hd')
  for (const [words, number] of [['9', 9], ['7', 7], ['2', 2], ['10', 10], ['1', 1], ['20', 20],
    ['SBS ONE', 3], ['sbsone', 3], ['SBS ONE HD', 30], ['7 Sydney', 7], ['7HD Sydney', 70]]) {
    assert.equal(await taken(words), number, words)
  }
})

test('the other channels of a network are found by name', async () => {
  for (const [words, number] of [['ABC News', 24], ['ABC Kids', 22], ['abc family', 22],
    ['7two', 72], ['seven mate', 74], ['9Gem', 92], ['nine go', 93], ['SBS Food', 33],
    ['10 drama', 12], ['triple j', 28], ['Double J', 200], ['NITV', 34], ['nick', 13],
    ['SBS World', 32]]) {
    assert.equal(await taken(words), number, words)
  }
})

test('words that fit several channels, or none, take no channel', async () => {
  const unclear = await mcp.call('whats_on', {channel: 'S'})
  assert.equal(unclear.code, 'channel_unclear')
  assert.ok(unclear.choices.length > 3)
  assert.ok(unclear.choices.every(({channel, number, name}) => channel && number && name))
  assert.equal((await mcp.call('whats_on', {channel: 'Fox Sports'})).code, 'no_channel')
  assert.equal((await mcp.call('whats_on', {channel: '555'})).code, 'no_channel')
  assert.equal((await mcp.call('whats_on', {channel: 'guide'})).code, 'no_channel')
})

test('two channels with one name are never a guess', async () => {
  await setChannels([...SYDNEY, [81, 'Local TV', SD], [82, 'Local TV', SD]])
  const {code, choices} = await mcp.call('record_time_span',
    {channel: 'local tv', start: 'now', end: new Date(Date.now() + 36e5).toISOString()})
  assert.equal(code, 'channel_unclear')
  assert.deepEqual(choices.map(({number}) => number), [81, 82])
  await setChannels(SYDNEY)
})

test('two channels with one number are no guess, and a cut list of choices says so', async () => {
  await setChannels([...SYDNEY, [9, 'Local 9', SD]])
  for (const channel of ['9', 'Nine']) {
    const {code, choices, more_choices: more} = await mcp.call('whats_on', {channel})
    assert.equal(code, 'channel_unclear', channel)
    assert.deepEqual([choices.map(({name}) => name).sort(), more],
      [['9 Sydney', 'Local 9'], undefined])
  }
  await setChannels([...'abcdefghijklmn'].map((letter, index) =>
    [300 + index, `Zebra${letter.repeat(6)}`, SD]))
  const {code, choices, more_choices: more} = await mcp.call('whats_on', {channel: 'zebra'})
  assert.deepEqual([code, choices.length, more], ['channel_unclear', 10, true])
  await setChannels(SYDNEY)
})

test('HD and SD in the words choose the channel, whatever the filter of the TV is', async () => {
  for (const filter of ['all', 'hd', 'sd']) {
    await setFilter(filter)
    for (const [words, number] of [['9 HD', 90], ['9hd', 90], ['HD 9', 90], ['Channel Nine HD', 90],
      ['Seven HD', 70], ['Ten HD', 10], ['ABC HD', 20], ['SBS hd', 30],
      ['nine gem HD', 92], ['9 SD', 9], ['Seven SD', 7], ['SBS SD', 3]]) {
      assert.equal(await taken(words), number, `${words} with ${filter}`)
    }
    await mcp.newKey()
  }
})

test('a channel that is not in HD is a choice and not an answer', async () => {
  const {code, choices} = await mcp.call('whats_on', {channel: 'ABC News HD'})
  assert.deepEqual([code, choices.map(({number}) => number)], ['channel_unclear', [24]])
  assert.deepEqual((await mcp.call('whats_on', {channel: '2 HD'})).choices
    .map(({number}) => number), [2])
  assert.equal((await mcp.call('whats_on', {channel: 'Fox Sports HD'})).code, 'no_channel')
  assert.equal((await mcp.call('whats_on', {channel: 'HD'})).code, 'no_channel')
})
