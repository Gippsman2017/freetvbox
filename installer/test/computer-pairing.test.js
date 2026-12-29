import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-pairing-'))
const {pairComputer} = await import('../src/computer-pairing.js')
const {connectToBox} = await import('../src/install.js')
const {loadBoxState, saveBoxState} = await import('../src/state.js')
const {ensureSshKey} = await import('../src/ssh-key.js')

const MAC = '00:11:22:33:44:55'

const fakeBox = ({code = '482915', refuse} = {}) => {
  const calls = []
  const request = async (url, {body, headers}) => {
    const sent = JSON.parse(body)
    calls.push({path: new URL(url).pathname, port: new URL(url).port, body: sent, headers})
    if (refuse) return reply(403, {error: refuse})
    if (url.endsWith('/start')) return reply(202, {expires_in: 120})
    return sent.code === code ? reply(200, {result: 'added'}) : reply(401, {error: 'wrong'})
  }
  return {calls, request}
}

const reply = (status, json) => ({status, ok: status < 300, json: async () => json})

const typing = (...answers) => {
  const warnings = []
  const questions = []
  return {warnings, questions, info: () => {}, warn: (text) => warnings.push(text),
    ask: async (question) => {
      questions.push(question)
      return answers.shift()
    }, interactive: () => true}
}

const keys = {makeKey: async () => '/keys/id_ed25519',
  readKey: async () => Buffer.from('ssh-ed25519 AAAAC3Nza computer\n')}

test('pairing asks the TV for a code, then sends the key with the typed code', async () => {
  const box = fakeBox()
  const keyFile = await pairComputer({host: '192.168.1.40', mac: MAC, ui: typing('482 915'),
    request: box.request, name: 'Jo laptop', ...keys})
  assert.equal(keyFile, '/keys/id_ed25519')
  assert.deepEqual(box.calls.map((call) => call.path), ['/computer-pairing/start',
    '/computer-pairing'])
  assert.equal(box.calls[0].port, '9990')
  assert.deepEqual(box.calls[1].headers, {'content-type': 'application/json'})
  assert.deepEqual(box.calls[0].body, {name: 'Jo laptop'})
  assert.deepEqual(box.calls[1].body, {code: '482915', key: 'ssh-ed25519 AAAAC3Nza computer',
    name: 'Jo laptop'})
  assert.equal((await loadBoxState(MAC)).mac, MAC)
})

test('a wrong code can be typed again', async () => {
  const ui = typing('111111', '482915')
  await pairComputer({host: 'box', mac: MAC, ui, request: fakeBox().request, ...keys})
  assert.deepEqual(ui.questions, ['Type the code from the TV: ', 'That code isn\'t right. Try again: '])
})

test('three wrong codes stop pairing', async () => {
  await assert.rejects(pairComputer({host: 'box', mac: MAC, ui: typing('1', '2', '3'),
    request: fakeBox().request, ...keys}), /code was not right/)
})

test('a refusal from the box stops pairing with its reason', async () => {
  await assert.rejects(pairComputer({host: 'box', mac: MAC, ui: typing('482915'),
    request: fakeBox({refuse: 'Pair a computer from the home network'}).request, ...keys}),
  /home network/)
})

test('an installed box with no box.json on this computer gets paired, then SSH opens', async () => {
  const paired = []
  const shell = {kind: 'ssh'}
  const connected = await connectToBox({host: '192.168.1.40', ui: typing(),
    status: async () => ({mac: '00:aa:bb:cc:dd:ee'}),
    pair: async ({mac}) => {
      paired.push(mac)
      return '/keys/new'
    },
    openSsh: async ({keyFile}) => (keyFile === '/keys/new' ? shell : null)})
  assert.equal(connected, shell)
  assert.deepEqual(paired, ['00:aa:bb:cc:dd:ee'])
})

const savedLogin = async (mac) => {
  await saveBoxState({mac, state: {mac, rootPassword: 'old'}})
  return ensureSshKey({mac})
}

const refusedKey = () => Object.assign(new Error('SSH failed.'), {code: 'connect',
  cause: Object.assign(new Error('refused'), {level: 'client-authentication'})})

const telnetClosed = async () => {
  throw Object.assign(new Error('refused'), {code: 'connect'})
}

test('a saved login that the box refuses leads to the code from the TV', async () => {
  const mac = '00:aa:bb:cc:dd:01'
  const oldKey = await savedLogin(mac)
  let paired = false
  const shell = {kind: 'ssh', run: async () => ({output: ''})}
  const connected = await connectToBox({host: 'box', ui: typing(), status: async () => ({mac}),
    openTelnet: telnetClosed, openSsh: async ({keyFile}) => {
      assert.equal(keyFile, oldKey)
      if (paired) return shell
      throw refusedKey()
    },
    pair: async () => {
      paired = true
      return oldKey
    }})
  assert.equal(connected, shell)
})

test('a refused login with no terminal says that the TV shows a code', async () => {
  const mac = '00:aa:bb:cc:dd:02'
  await savedLogin(mac)
  await assert.rejects(connectToBox({host: 'box', status: async () => ({mac}),
    openTelnet: telnetClosed, openSsh: async () => { throw refusedKey() }}),
  (error) => /did not accept a login/.test(error.message) && /code from the TV/.test(error.advice))
})

test('a report from a computer with no login, or a refused one, says so and never starts to pair', async () => {
  const {readBoxReport} = await import('../../installer-app/src/box-report.js')
  const {doctor} = await import('../src/manage.js')
  const refused = '00:aa:bb:cc:dd:07'
  await savedLogin(refused)
  for (const mac of ['00:aa:bb:cc:dd:08', refused]) {
    const connect = ({host}) => connectToBox({host, status: async () => ({mac}), openTelnet: telnetClosed,
      openSsh: async () => { throw refusedKey() }, pair: () => assert.fail('It started to pair.')})
    await assert.rejects(readBoxReport({host: 'box', mac, read: (box) => doctor({...box, connect})}),
      {code: 'auth', reportStop: 'other-computer'})
  }
})

test('a changed host key shows its own message, and after its advice the code is offered', async () => {
  const mac = '00:aa:bb:cc:dd:03'
  const keyFile = await savedLogin(mac)
  const changed = Object.assign(new Error('The SSH host key changed.'), {code: 'host-key'})
  const connect = (error, pair) => connectToBox({host: 'box', ui: typing(),
    status: async () => ({mac}), openTelnet: telnetClosed, openSsh: async () => { throw error }, pair})
  await assert.rejects(connect(changed, () => assert.fail('it paired')), /host key changed/)
  const reached = new Error('the code was asked for')
  await assert.rejects(connect(refusedKey(), async () => { throw reached }), reached)
  assert.ok(keyFile)
})

test('a box that does not answer over SSH yet does not ask for a code', async () => {
  const mac = '00:aa:bb:cc:dd:04'
  await savedLogin(mac)
  await assert.rejects(connectToBox({host: 'box', ui: typing(), status: async () => ({mac}),
    openTelnet: telnetClosed, pair: () => assert.fail('it paired'),
    openSsh: async () => { throw Object.assign(new Error('no'), {code: 'connect'}) }}),
  /did not answer this computer over SSH/)
})

test('a stopped uninstall with no login here points at the computer of the install', async () => {
  await assert.rejects(connectToBox({host: 'box', ui: typing(), status: async () => null,
    openTelnet: async () => { throw Object.assign(new Error('denied'), {code: 'auth'}) },
    pair: () => assert.fail('it paired')}),
  (error) => /not on this computer/.test(error.message) &&
    /computer that installed Freetvbox/.test(error.advice))
})
