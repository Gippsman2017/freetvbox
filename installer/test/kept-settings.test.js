import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {parseKeptSettings, keptContents, entriesPlan, rulesPlan, mergedSettings, keptChannelMatch,
  restoredFiles, KEPT_VERSION, MARKERS, TEXT_FILES} from '../src/kept-settings.js'
import {namesOf, unmatchedParts} from '../src/kept-rest.js'
import {channelIndex} from '../src/fetch-channels.js'
import {makeBox, at, write, dvrEntry, writeChannel, TVHEADEND, CHANNEL_GRID, CHANNEL_LIST, MINE_TITLE, DLNA_NAME, IMPORTED_NAME, REPO}
  from './uninstall-fixtures.js'

test('the shell writer and the reader agree on every byte, version and section', () => {
  const box = makeBox()
  const exported = box.sh(['export', '-'])
  assert.equal(exported.status, 0, exported.stderr)
  const parsed = parseKeptSettings(exported.stdout)
  assert.equal(parsed.version, KEPT_VERSION)
  assert.equal(parsed.freetvbox, '0.63.3')
  assert.match(parsed.kept, /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}[+-]\d{4}$/)
  assert.equal(parsed.wifiNetwork, 'Home')
  assert.deepEqual(parsed.markers, ['dlna-disabled'])
  assert.deepEqual(parsed.dropped, ['web-app-pairing', 'tailscale', 'bluetooth-remote',
    'wifi-password', 'developer-keys'])
  assert.equal(parsed.files['dlna-name'], DLNA_NAME)
  assert.equal(parsed.files['remote-keys.txt'], 'up\t0000c200\ndown\t0000c400\n')
  const contents = keptContents(parsed)
  const mine = contents.entries.find((entry) => entry.uuid === 'entry-2')
  assert.equal(mine.conf.title.eng, MINE_TITLE)
  assert.deepEqual(contents.channels.get('old-ten'), {name: '10 HD', number: 10})
  assert.equal(contents.rules[0].conf.name, 'Gogglebox')
})

const ODD = 'Odd "Two", \\ é {"uuid":"x"}'

const exportedChannels = (box) => {
  const {stdout, stderr} = box.sh(['export', '-'])
  assert.equal(stderr, '')
  const {channels} = keptContents(parseKeptSettings(stdout))
  return ['old-nine', 'old-ten', 'old-odd'].map((uuid) => channels.get(uuid))
}

test('the export holds the number and name of each channel, with the recorder on or off', () => {
  const box = makeBox()
  writeChannel({root: box.root, uuid: 'old-odd', number: 72, name: ODD})
  assert.doesNotMatch(fs.readFileSync(at(box, `${TVHEADEND}/channel/config/old-odd`), 'utf8'),
    /"name"|"number": [1-9]/)
  const all = [{name: '9HD Sydney', number: 9}, {name: '10 HD', number: 10}, {name: ODD, number: 72}]
  const list = fs.readFileSync(at(box, CHANNEL_LIST))
  fs.rmSync(at(box, CHANNEL_LIST))
  assert.deepEqual(exportedChannels(box), all)
  fs.writeFileSync(at(box, CHANNEL_LIST), list)
  fs.rmSync(at(box, CHANNEL_GRID))
  assert.deepEqual(exportedChannels(box), all)
})

const oldSet = (...lines) => keptContents(parseKeptSettings(['freetvbox-kept-settings 1',
  ...['old-ten', 'old-nine', 'old-seven', 'old-two', 'old-gone'].flatMap((uuid) =>
    [`file channel/${uuid}`, `|{"number": 0, "services": ["service-${uuid}"]}`]),
  ...lines, 'end'].join('\n')))

const sixChannels = () => ({...emptyContext(), index: channelIndex({channels: [
  {uuid: 'new-ten', name: '10 HD', number: 10}, {uuid: 'new-ten-copy', name: '10 HD', number: 15},
  {uuid: 'new-nine', name: '9HD Sydney', number: 9}, {uuid: 'new-seven', name: '7 Sydney', number: 70},
  {uuid: 'new-two', name: 'ABC TV', number: 2}]})})

test('a set whose channel files have no names finds them in its own lines and recordings', () => {
  const contents = oldSet('file favourites.txt', '|old-ten\t15\t10 HD', '|old-gone\t77\tGone TV',
    'file hidden-channels.txt', '|old-seven\t70\t7 Sydney',
    'file reminders.txt', '|2000\t3000\t2\t5\told-two\tABC TV\tNews at two',
    '|2000\t3000\t77\t5\told-gone\tGone TV\tLost news', '|10\t20\t77\t5\told-gone\tGone TV\tPast news',
    'file remote-buttons', '|netflix=channel old-seven', '|apps=channel old-gone',
    'file recording/r', '|{"channel": "old-nine", "channelname": "9HD Sydney", "start": 5}',
    'file recording/s', '|{"channel": "old-gone", "channelname": "Gone TV", "start": 5000, "title": {"eng": "Later show"}}',
    ...['ten', 'seven', 'two', 'nine', 'gone'].flatMap((name) =>
      [`file autorec/${name}`, `|{"name": "Show ${name}", "channel": "old-${name}"}`]))
  const context = sixChannels()
  const rules = rulesPlan({contents, context})
  assert.deepEqual(rules.map(({conf}) => conf?.channel),
    ['new-ten-copy', 'new-seven', 'new-two', 'new-nine', undefined])
  const files = restoredFiles({contents, context, current: {}, entryUuids: new Map(),
    ruleUuids: new Map(), now: 1000})
  assert.equal(files['favourites.txt'], 'new-ten-copy\t15\t10 HD\n')
  assert.match(files['reminders.txt'], /\tnew-two\tABC TV\tNews at two\n$/)
  assert.equal(files['remote-buttons'], 'netflix=channel new-seven\n')
  const ruleUuids = new Map(rules.filter(({action}) => action === 'create').map(({uuid}) => [uuid, 'x']))
  const entries = entriesPlan({contents, present: new Map(), context, now: 1000})
  assert.deepEqual(namesOf(unmatchedParts({contents, context, rules, ruleUuids, entries, now: 1000})),
    {series: ['Show gone'], scheduled: ['Later show'], favourites: ['Gone TV'],
      reminders: ['Lost news'], buttons: ['Apps button'], stopped: [], unreadable: [],
      renamed: [], unread: []})
})

test('the settings file holds no Wi-Fi password, pairing key or Bluetooth key', () => {
  const box = makeBox()
  const {stdout} = box.sh(['export', '-'])
  for (const secret of ['psk=', 'secret', 'token', 'bond', 'tailnet']) {
    assert.doesNotMatch(stdout, new RegExp(secret))
  }
})

test('a kept set from 0.63.4, with no settings file, reads as version 0', () => {
  const box = makeBox()
  const set = 'tmp/sda1/freetvbox-kept/20261215000000'
  write(box.root, `${set}/recordings/Old.ts`, 'old video')
  write(box.root, `${set}/dvr/log/old-entry`, dvrEntry({comment: '', filename: '/recordings/Old.ts',
    title: 'Old show'}))
  write(box.root, `${set}/dvr/log/fetch-entry`, dvrEntry({comment: 'fetch-import 5 record5',
    filename: `/recordings/Imported/${IMPORTED_NAME}`}))
  const read = box.sh(['kept-read', '20261215000000'])
  assert.equal(read.status, 0, read.stdout)
  const contents = keptContents(parseKeptSettings(read.stdout))
  assert.equal(contents.version, 0)
  assert.deepEqual(contents.text, {})
  assert.deepEqual([...contents.channels.values()], [{name: '9HD Sydney', number: 0}])
  const plan = entriesPlan({contents, present: new Map([['/recordings/Old.ts', '/recordings/Old.ts']]),
    context: emptyContext(), now: 0})
  assert.deepEqual(plan.map((entry) => [entry.uuid, entry.action]).sort(),
    [['fetch-entry', 'skip'], ['old-entry', 'create']])
  assert.equal(plan.find((entry) => entry.uuid === 'old-entry').conf.title.eng, 'Old show')
})

test('a newer version is refused, a truncated file is refused and unknown lines are ignored', () => {
  assert.throws(() => parseKeptSettings(`freetvbox-kept-settings ${KEPT_VERSION + 1}\nend\n`),
    /version 2; this installer reads up to version 1/)
  assert.throws(() => parseKeptSettings('freetvbox-kept-settings 1\nfile settings.conf\n|a=1\n'),
    /incomplete/)
  assert.throws(() => parseKeptSettings('{"format": "freetvbox-settings"}'), /not a Freetvbox/)
  const parsed = parseKeptSettings('freetvbox-kept-settings 1\nfuture-key yes\nfile settings.conf\n' +
    '|clock=24\n|\nmarker not-ours\nend\n')
  assert.equal(parsed.files['settings.conf'], 'clock=24\n\n')
  assert.deepEqual(parsed.markers, [])
})

test('every kept set the uninstall writes reads back, and the box copy matches the request copy', () => {
  const box = makeBox()
  const request = box.sh(['request', 'a'])
  assert.equal(request.status, 0, request.stdout)
  const id = /^plan_id=(\d+)$/m.exec(request.stdout)[1]
  const staged = fs.readFileSync(at(box, 'tmp/sda1/freetvbox/kept-settings.txt'), 'utf8')
  box.sh(['check'])
  assert.equal(box.sh(['run']).status, 0)
  const kept = fs.readFileSync(at(box, `tmp/sda1/freetvbox-kept/${id}/settings.txt`), 'utf8')
  assert.equal(kept, staged)
  assert.equal(parseKeptSettings(kept).version, KEPT_VERSION)
  assert.ok(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${id}/games/saves/blocks.sav`)))
})

test('series rules map to the new channel, drop stale ids and skip an unknown channel', () => {
  const contents = keptContents(parseKeptSettings([
    'freetvbox-kept-settings 1',
    'file channel/old-ten', '|{"name": "10 HD", "number": 10}',
    'file autorec/a', '|{"name": "Gogglebox", "channel": "old-ten", "config_name": "x", "tag": ["t"]}',
    'file autorec/b', '|{"name": "Lost", "channel": "old-gone"}',
    'file autorec/c', '|{"name": "Anywhere"}',
    'end'].join('\n')))
  const plan = rulesPlan({contents, context: {...emptyContext(), dvrConfig: 'new-config'}})
  assert.deepEqual(plan.map((rule) => rule.action), ['create', 'skip', 'create'])
  assert.deepEqual(plan[0].conf, {name: 'Gogglebox', channel: 'new-ten', config_name: 'new-config'})
  assert.equal(plan[2].conf.channel, undefined)
})

test('kept settings win over the fresh install and keep keys only the fresh install has', () => {
  assert.equal(mergedSettings({current: 'clock=24\nvolume=5\n', kept: 'clock=12\nsubtitles=1\n'}),
    'clock=12\nvolume=5\nsubtitles=1\n')
})

test('a kept channel maps by name and network first, never to another city by number', () => {
  const index = channelIndex({channels: [
    {uuid: 'seven-brisbane', name: '7 Brisbane', number: 7},
    {uuid: 'nine-sydney', name: '9HD Sydney', number: 6},
    {uuid: 'ten', name: '10 HD', number: 10},
    {uuid: 'ten-perth', name: '10 HD Perth', number: 13},
  ]})
  assert.equal(keptChannelMatch(index, {number: 7, name: '9HD Sydney'}).uuid, 'nine-sydney')
  assert.equal(keptChannelMatch(index, {number: 7, name: '7 Sydney'}).uuid, 'seven-brisbane')
  assert.equal(keptChannelMatch(index, {number: 7, name: 'SBS'}), null)
  assert.equal(keptChannelMatch(index, {number: 13, name: '10 HD Sydney'}).uuid, 'ten-perth')
})

test('the TV accepts only the uninstall script version that the script carries', () => {
  const header = fs.readFileSync(`${REPO}/freetvboxd/uninstall.h`, 'utf8')
  const line = /UNINSTALL_SCRIPT_VERSION_LINE "\\n(.*)\\n"/.exec(header)[1]
  const script = fs.readFileSync(`${REPO}/boot-hook/uninstall.sh`, 'utf8')
  assert.equal(script.split('\n')[1], line)
})

test('no matching favourite channel stages no favourites file', () => {
  const contents = keptContents(parseKeptSettings(['freetvbox-kept-settings 1',
    'file favourites.txt', '|old-x\t77\tGone TV', 'end'].join('\n')))
  const files = restoredFiles({contents, context: emptyContext(), current: {},
    entryUuids: new Map(), ruleUuids: new Map(), now: 0})
  assert.equal(files['favourites.txt'], undefined)
})

test('every settings file that the uninstall keeps has a place in the restore', () => {
  const script = fs.readFileSync(`${REPO}/boot-hook/uninstall.sh`, 'utf8')
  const listIn = (name) => new RegExp(`^${name}="([^"]*)"`, 'm').exec(script)[1].split(/\s+/).sort()
  assert.deepEqual([...TEXT_FILES].sort(), listIn('kept_text_files'))
  assert.deepEqual([...MARKERS].sort(), listIn('kept_markers'))
  const sample = {'favourites.txt': 'old-ten\t10\t10 HD'}
  const contents = keptContents(parseKeptSettings(['freetvbox-kept-settings 1',
    ...listIn('kept_text_files').flatMap((name) => [`file ${name}`, `|${sample[name] || ''}`]),
    'end'].join('\n')))
  const files = restoredFiles({contents, context: emptyContext(), current: {},
    entryUuids: new Map(), ruleUuids: new Map(), now: 0})
  assert.deepEqual(Object.keys(files).sort(), listIn('kept_text_files'))
})

test('the places of the remote buttons come back, with each channel under its new id', () => {
  const contents = keptContents(parseKeptSettings(['freetvbox-kept-settings 1',
    'file remote-buttons', '|netflix=channel old-ten', '|apps=channel old-gone',
    '|extra_1 0000c500=games', '|extra_2 0000c600=channel old-gone',
    '|extra_3 0000c700=channel stream-0123456789abcdef',
    'file channel/old-ten', '|{"name": "10 HD", "number": 10}', 'end'].join('\n')))
  const files = restoredFiles({contents, context: emptyContext(), current: {},
    entryUuids: new Map(), ruleUuids: new Map(), now: 0})
  assert.equal(files['remote-buttons'], ['netflix=channel new-ten', 'extra_1 0000c500=games',
    'extra_2 0000c600=nothing', 'extra_3 0000c700=channel stream-0123456789abcdef', '']
    .join('\n'))
})

const emptyContext = () => ({
  index: channelIndex({channels: [{uuid: 'new-ten', name: '10 HD', number: 10},
    {uuid: 'new-nine', name: '9HD Sydney', number: 9}]}),
  entries: [], rules: [], events: [], dvrConfig: null,
})
