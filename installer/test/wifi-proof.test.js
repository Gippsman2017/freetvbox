import {test} from 'node:test'
import assert from 'node:assert/strict'
import net from 'node:net'
import {portState} from '../src/discover.js'
import {isOnFetchOverWifi, hostOf, normalMac, findReturnedBoxes, rememberWifiMac} from '../src/wifi-proof.js'

const WIFI = '0c:56:5c:8b:21:d4'
const MAC_ARP = '? (192.168.1.1) at a0:b1:c2:d3:e4:f5 on en0 ifscope [ethernet]\n' +
  '? (192.168.1.52) at c:56:5c:8b:21:d4 on en0 ifscope [ethernet]\n' +
  '? (192.168.1.60) at (incomplete) on en0 ifscope [ethernet]'
const WINDOWS_ARP = 'Interface: 192.168.1.9 --- 0x7\r\n' +
  '  Internet Address      Physical Address      Type\r\n' +
  '  192.168.1.52          0c-56-5c-8b-21-d4     dynamic\r\n'

const check = (changes = {}) => isOnFetchOverWifi({wifiMac: WIFI, find: async () => [],
  readArp: async () => MAC_ARP, replies: async () => true, stateOf: async () => 'refused', ...changes})

test('the address of a MAC address, as Mac and Windows print it', () => {
  assert.equal(hostOf({table: MAC_ARP, mac: WIFI}), '192.168.1.52')
  assert.equal(hostOf({table: WINDOWS_ARP, mac: WIFI}), '192.168.1.52')
  assert.equal(hostOf({table: MAC_ARP, mac: '0c:56:5c:8b:21:d5'}), null)
  assert.equal(normalMac('00:00:00:00:00:00'), null)
  assert.equal(normalMac('(incomplete)'), null)
})

test('the box answers on Wi-Fi and Freetvbox does not', async () => {
  assert.equal(await check(), true)
})

test('an old line in the address table is no answer', async () => {
  assert.equal(await check({replies: async () => false}), false)
})

test('an address that another device took is no answer', async () => {
  const tables = [MAC_ARP, MAC_ARP.replace('c:56:5c:8b:21:d4', 'aa:bb:cc:dd:ee:ff')]
  assert.equal(await check({readArp: async () => tables.shift()}), false)
})

test('any port of Freetvbox or of the login that still answers is no proof', async () => {
  for (const open of [22, 23, 9981, 9990]) {
    assert.equal(await check({stateOf: async ({port}) => (port === open ? 'open' : 'refused')}), false, String(open))
  }
  assert.equal(await check({find: async () => [{host: '192.168.1.52'}]}), false)
})

test('a firewall that blocks every connection is no proof, and one refusal is enough', async () => {
  assert.equal(await check({stateOf: async () => 'silent'}), false)
  assert.equal(await check({stateOf: async ({port}) => (port === 23 ? 'refused' : 'silent')}), true)
})

test('a port is open, refused, or silent for every other error', async () => {
  const server = net.createServer().listen(0, '127.0.0.1')
  await new Promise((resolve) => server.once('listening', resolve))
  const target = {host: '127.0.0.1', port: server.address().port, timeoutMs: 1000}
  assert.equal(await portState(target), 'open')
  await new Promise((resolve) => server.close(resolve))
  assert.equal(await portState(target), 'refused')
  assert.equal(await portState({host: 'no-such-name.invalid', port: 23, timeoutMs: 1000}), 'silent')
})

test('a box that drops off the network during the check is no proof', async () => {
  const replies = [true, false]
  assert.equal(await check({replies: async () => replies.shift()}), false)
})

test('no saved Wi-Fi address is no proof', async () => {
  for (const wifiMac of [undefined, null, '', '00:00:00:00:00:00']) {
    assert.equal(await check({wifiMac}), false)
  }
})

const FIRST = {mac: '0c:56:5c:00:00:01', wifiMac: WIFI}
const SECOND = {mac: '0c:56:5c:00:00:02', wifiMac: '0c:56:5c:8b:21:d5'}

const returned = async ({answers, saved = [FIRST, SECOND], presentMacs = []}) => {
  const waits = []
  const proofs = await findReturnedBoxes({presentMacs, readBoxes: async () => saved,
    pause: async (ms) => waits.push(ms),
    onWifi: async ({wifiMac}) => (answers[wifiMac] ?? []).shift() ?? false})
  return {proofs, waits}
}

test('a saved box needs two good checks a minute apart, and a second box is left alone', async () => {
  const {proofs, waits} = await returned({answers: {[WIFI]: [true, true]}})
  assert.deepEqual(proofs, [{mac: FIRST.mac, by: 'wifi'}])
  assert.deepEqual(waits, [60000])
  assert.deepEqual((await returned({answers: {[WIFI]: [true, false]}})).proofs, [])
  assert.deepEqual((await returned({answers: {}})).waits, [])
})

test('a box that still answers, or that has no saved Wi-Fi address, is not checked', async () => {
  const answers = () => ({[WIFI]: [true, true]})
  assert.deepEqual((await returned({answers: answers(),
    presentMacs: ['0C:56:5C:00:00:01']})).proofs, [])
  assert.deepEqual((await returned({answers: answers(), saved: [{mac: FIRST.mac}]})).proofs, [])
})

test('a sign-in saves the Wi-Fi address and keeps the rest of the login', async () => {
  const saves = []
  const signIn = (output, state) => rememberWifiMac({shell: {run: async () => ({output})},
    loadState: async () => state, saveState: async (entry) => saves.push(entry)})
  const login = {mac: FIRST.mac, rootPassword: 'secret', originalMemconfig: 'x'}
  await signIn(`${FIRST.mac}\n${WIFI}`, login)
  assert.deepEqual(saves, [{mac: FIRST.mac, state: {...login, wifiMac: WIFI}}])
  await signIn(`${FIRST.mac}\n${WIFI}`, {...login, wifiMac: WIFI})
  await signIn(`${FIRST.mac}\n${WIFI}`, null)
  await signIn(FIRST.mac, login)
  assert.equal(saves.length, 1)
})
