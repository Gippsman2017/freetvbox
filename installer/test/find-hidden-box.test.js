import {test} from 'node:test'
import assert from 'node:assert/strict'
import {EventEmitter} from 'node:events'
import {findHiddenBoxes, findHiddenFromTerminal} from '../src/find-hidden-box.js'
import {callPortmap, isReplyTo, portmapCall} from '../src/portmap-call.js'
import {chooseBox} from '../src/guide.js'
import {neighboursIn} from '../src/reach-network.js'
import {reachFailure} from '../src/reach-words.js'

const MAC = '0c:56:5c:6f:4c:b1'
const OTHER_MAC = '0c:56:5c:00:3c:4d'
const HOME = '192.168.1.57'
const EN0 = {id: 'en0', name: 'en0', isMain: true}
const macLine = (host, mac = 'c:56:5c:6f:4c:b1') => `? (${host}) at ${mac} on en0 ifscope [ethernet]`

const ipv4 = (address, netmask = '255.255.255.0') =>
  ({family: 'IPv4', address, netmask, internal: false})

const pretend = ({interfaces = {en0: [ipv4('192.168.1.20')]}, table = () => macLine('10.245.252.66'),
  answering = ['10.245.252.66'], macs = [MAC], old = null, addFailure, giveAddress, ...more} = {}) => {
  const calls = []
  const state = {isAdded: false, reads: 0}
  return {calls, listenMs: 30, settleMs: 5, pauseMs: 1, answerMs: 0, ...more,
    note: {write: async ({address}) => { calls.push(`note ${address}`) }, leftover: async () => null,
      forget: async () => { calls.push('forget') }, keep: async () => {}, current: async () => old},
    ask: more.ask ?? (async () => { calls.push('ask'); return true }),
    interfaces: () => interfaces,
    cards: more.cards ?? (async () => [EN0]),
    macsNear: more.macsNear ?? (async () => macs),
    sourceFor: more.sourceFor ?? (async (host) => host.startsWith('10.') && state.isAdded
      ? '10.0.0.88' : '192.168.1.20'),
    isUsed: more.isUsed ?? (async () => false),
    readNeighbours: async () => table(state.reads++),
    callPortmap: more.callPortmap ?? (() => ({close: () => { calls.push('quiet') }})),
    probe: async ({host}) => {
      calls.push(`probe ${host}`)
      return answering.includes(host) || !host.startsWith('10.') ? {host, kind: 'service-mode'} : null
    },
    giveAddress: giveAddress ?? (async () => HOME),
    addAddress: async ({card, address}) => {
      calls.push(`add ${card} ${address}`)
      if (addFailure) throw reachFailure({reason: addFailure})
      state.isAdded = true
      return {release: async () => { calls.push('remove'); state.isAdded = false; return true }}
    }}
}

const without = (calls) => calls.filter((call) => !/^(probe|quiet)/.test(call))

test('each system prints a neighbour on one line, and only a full MAC counts', () => {
  assert.deepEqual(neighboursIn([macLine('10.245.252.66'),
    '? (192.168.1.27) at (incomplete) on en0 ifscope [ethernet]'].join('\n')),
  [{host: '10.245.252.66', mac: MAC}])
  assert.deepEqual(neighboursIn(
    'IP address       HW type     Flags       HW address            Mask     Device\n' +
    '10.204.236.90    0x1         0x2         0c:56:5c:00:1a:2b     *        eth0\n' +
    '10.1.2.3         0x1         0x0         00:00:00:00:00:00     *        eth0\n'),
  [{host: '10.204.236.90', mac: '0c:56:5c:00:1a:2b'}])
  assert.deepEqual(neighboursIn('\r\nInterface: 192.168.1.20 --- 0xc\r\n' +
    '  Internetadresse       Physische Adresse     Typ\r\n' +
    '  10.204.236.90         0c-56-5c-00-1a-2b     dynamisch\r\n'),
  [{host: '10.204.236.90', mac: '0c:56:5c:00:1a:2b'}])
})

test('a box with a black TV is found, moved home, and the address goes', async () => {
  const network = pretend()
  const {boxes, isLeftover} = await findHiddenBoxes(network)
  assert.deepEqual(boxes, [{host: HOME, kind: 'service-mode', mac: MAC}])
  assert.equal(isLeftover, false)
  assert.deepEqual(without(network.calls),
    ['ask', 'note 10.0.0.88', 'add en0 10.0.0.88', 'remove', 'forget'])
})

test('a portmap reply fills the table, and the MAC still decides', async () => {
  const replying = (...hosts) => ({from, onReply}) => {
    assert.equal(from, '10.0.0.88')
    hosts.forEach(onReply)
    return {close: () => {}}
  }
  const table = (mac) => () => network.calls.includes('probe 10.4.5.6') ? macLine('10.4.5.6', mac) : ''
  let network = pretend({answering: ['10.4.5.6'], callPortmap: replying('10.4.5.6'), table: table()})
  assert.equal((await findHiddenBoxes(network)).boxes[0].host, HOME)
  const given = []
  network = pretend({answering: ['10.4.5.6'], callPortmap: replying('10.4.5.6', '192.168.1.9'),
    table: table('b0:e4:d5:84:62:95'), giveAddress: async ({host}) => { given.push(host) }})
  await assert.rejects(findHiddenBoxes(network), (error) => /unplug the HDMI cable/.test(error.advice))
  assert.deepEqual(given, [])
  assert.ok(!network.calls.includes('probe 192.168.1.9'))
})

test('the portmap call has its ten words, and only a reply with the same number counts', () => {
  const call = portmapCall(7)
  assert.deepEqual(Array.from({length: 10}, (_, index) => call.readUInt32BE(index * 4)),
    [7, 0, 2, 100000, 2, 0, 0, 0, 0, 0])
  const reply = Buffer.alloc(24)
  reply.writeUInt32BE(7, 0)
  assert.equal(isReplyTo({id: 7, reply}), false)
  reply.writeUInt32BE(1, 4)
  assert.equal(isReplyTo({id: 7, reply}), true)
  assert.equal(isReplyTo({id: 8, reply}), false)
  assert.equal(isReplyTo({id: 7, reply: Buffer.alloc(3)}), false)
})

test('an address that is not ready yet, as in Windows, is tried again each turn', async () => {
  const sent = []
  const state = {opened: 0}
  const createSocket = () => {
    const isReady = ++state.opened > 2
    return Object.assign(new EventEmitter(), {close: () => {}, setBroadcast: () => {},
      send: (_call, port, address) => sent.push(`${address}:${port}`),
      bind(_options, onBound) {
        setImmediate(() => isReady ? onBound() : this.emit('error', new Error('EADDRNOTAVAIL')))
      }})
  }
  const portmap = callPortmap({from: '10.0.0.88', onReply: () => {}, everyMs: 5, createSocket})
  while (!sent.length) await new Promise((resolve) => setTimeout(resolve, 2))
  portmap.close()
  assert.equal(state.opened, 3)
  assert.deepEqual(sent.slice(0, 2), ['10.255.255.255:111', '255.255.255.255:111'])
})

const STOPS = [
  ['wide-network', {interfaces: {en0: [ipv4('10.0.0.5', '255.0.0.0')]}}],
  ['vpn', {sourceFor: async (host) => host.startsWith('10.') ? '10.8.0.2' : '192.168.1.20'}],
  ['address-in-use', {interfaces: {en0: [ipv4('10.0.0.5')]}, isUsed: async () => true}],
  ['busy', {old: {card: 'en0', address: '10.0.0.88', isBusy: true}}],
  ['hidden-not-here', {cards: async () => []}],
]

for (const [code, setting] of STOPS) {
  test(`${code}: stops before the question, with nothing changed`, async () => {
    const network = pretend(setting)
    await assert.rejects(findHiddenBoxes(network), (error) => error.code === code && error.advice.length > 0)
    assert.deepEqual(network.calls, [])
  })
}

test('No, a refused password and a wrong route change nothing that stays', async () => {
  const no = pretend({ask: async () => false})
  await assert.rejects(findHiddenBoxes(no), {code: 'cancelled'})
  assert.deepEqual(no.calls, [])
  await assert.rejects(findHiddenBoxes(pretend({addFailure: 'refused'})), {code: 'refused'})
  const wrong = pretend({sourceFor: async () => '192.168.1.20'})
  await assert.rejects(findHiddenBoxes(wrong), {code: 'unavailable'})
  assert.deepEqual(wrong.calls.slice(-2), ['remove', 'forget'])
})

test('devices at home, other makers and silent addresses are never signed in to', async () => {
  const given = []
  const network = pretend({interfaces: {en0: [ipv4('10.0.0.5')]}, answering: ['10.0.0.31', '10.9.9.9'],
    table: () => [macLine('10.0.0.31'), macLine('10.9.9.9', 'b0:e4:d5:84:62:95'),
      macLine('10.3.3.3')].join('\n'),
    giveAddress: async ({host}) => { given.push(host); return HOME }})
  await assert.rejects(findHiddenBoxes(network), {code: 'hidden-no-reply'})
  assert.deepEqual(given, [])
  assert.ok(!network.calls.includes('probe 10.0.0.31'))
  assert.equal(network.calls.at(-1), 'forget')
})

test('10.0.0.77 comes last, and only when nothing else answers', async () => {
  const network = pretend({answering: ['10.0.0.77'],
    table: () => network.calls.includes('probe 10.0.0.77') ? macLine('10.0.0.77') : ''})
  assert.equal((await findHiddenBoxes(network)).boxes[0].host, HOME)
  const found = pretend()
  await findHiddenBoxes(found)
  assert.ok(!found.calls.includes('probe 10.0.0.77'))
})

test('a box that restarts is met at its new address, also when the first sign-in broke', async () => {
  const network = pretend({answering: ['10.1.1.1', '10.2.2.2'],
    table: (reads) => reads < 3 ? macLine('10.1.1.1')
      : [macLine('10.1.1.1'), macLine('10.2.2.2')].join('\n'),
    giveAddress: async ({host}) => {
      if (host === '10.1.1.1') throw new Error('The connection closed.')
      return HOME
    }})
  assert.deepEqual((await findHiddenBoxes(network)).boxes.map(({mac}) => mac), [MAC])
})

test('two boxes are both met, and one that fails does not hide the other', async () => {
  const table = () => [macLine('10.1.1.1'), macLine('10.2.2.2', OTHER_MAC)].join('\n')
  const setting = {table, macs: [MAC, OTHER_MAC], answering: ['10.1.1.1', '10.2.2.2']}
  const giveAddress = async ({host}) => `192.168.1.5${host.at(-1)}`
  const both = await findHiddenBoxes(pretend({...setting, giveAddress}))
  assert.deepEqual(both.boxes.map(({host, mac}) => [host, mac]),
    [['192.168.1.51', MAC], ['192.168.1.52', OTHER_MAC]])
  const one = await findHiddenBoxes(pretend({...setting, giveAddress: async ({host}) => {
    if (host === '10.1.1.1') throw reachFailure({reason: 'no-lease'})
    return HOME
  }}))
  assert.deepEqual(one.boxes.map(({mac}) => mac), [OTHER_MAC])
})

test('an address that the computer had before is used with no question, and stays', async () => {
  const interfaces = {en0: [ipv4('192.168.1.20'), ipv4('10.0.0.88', '255.0.0.0')]}
  const network = pretend({interfaces})
  assert.equal((await findHiddenBoxes(network)).boxes[0].host, HOME)
  assert.deepEqual(without(network.calls), [])
})

test('the card that sees the box gets the address', async () => {
  const network = pretend({cards: async () => [EN0, {id: 'en7', name: 'en7'}],
    macsNear: async ({id}) => id === 'en7' ? [MAC] : []})
  await findHiddenBoxes(network)
  assert.ok(network.calls.includes('add en7 10.0.0.88'))
})

const terminal = (answers) => {
  const said = []
  const say = (text) => said.push(text)
  return {said, title: say, info: say, warn: say, line: say, interactive: () => true, canAnswer: () => true,
    ask: async () => answers.shift() ?? '', pause: async () => {}, choose: async () => 0,
    step: async (_label, action) => action()}
}

test('install with no address: the word find looks for the box, and a failure asks again', async () => {
  const ui = terminal(['find', 'FIND'])
  const replies = [() => { throw reachFailure({reason: 'vpn'}) }, () => [{host: HOME, mac: MAC}]]
  const host = await chooseBox({ui, find: async () => [], findHidden: async () => replies.shift()()})
  assert.equal(host, HOME)
  assert.match(ui.said.join('\n'), /Type "find"[^]*A VPN on this computer is in the way/)
})

test('the terminal asks once and tells each address by MAC when there are two', async () => {
  const ui = terminal(['y'])
  const {ask, ...network} = pretend({macs: [MAC, OTHER_MAC], answering: ['10.1.1.1', '10.2.2.2'],
    table: () => [macLine('10.1.1.1'), macLine('10.2.2.2', OTHER_MAC)].join('\n'),
    giveAddress: async ({host}) => `192.168.1.5${host.at(-1)}`})
  await findHiddenFromTerminal({ui, ...network})
  assert.match(ui.said.join('\n'), /ends in 6F:4C:B1 is now at 192\.168\.1\.51/)
})
