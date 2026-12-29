import {test, before, after} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import net from 'node:net'
import path from 'node:path'
import {SECOND_PORT, causeOf, connectOverSsh, stageOf, trySsh} from '../src/ssh-check.js'
import {knownHostsFileFor, openSshShell, saveSshPort} from '../src/ssh.js'
import {ensureSshKey} from '../src/ssh-key.js'
import {makeFailureReport} from '../src/failure-report.js'
import {newHostKey, startSshServer, temporaryFolder} from './ssh-server-fixture.js'

const HOST = '127.0.0.1'
const FAST = {pauseMs: 10}
let folder
let keyFile

before(async () => {
  folder = temporaryFolder()
  keyFile = await ensureSshKey({mac: '0c:56:5c:00:00:02', directory: path.join(folder, 'box')})
})

after(() => fs.rmSync(folder, {recursive: true}))

const freePort = () => new Promise((resolve) => {
  const server = net.createServer().listen(0, HOST, () => {
    const {port} = server.address()
    server.close(() => resolve(port))
  })
})

const serve = ({port, key = `${keyFile}.pub`}) => startSshServer({folder: path.join(folder, String(port)),
  hostKeys: [newHostKey()], port, authorised: () => fs.readFileSync(key)})

const opener = (port) => (access) => openSshShell({...access, port})

const boxWith = ({state = [], onRepair = async () => []}) => {
  const commands = []
  return {commands, run: async (command) => {
    commands.push(command)
    const lines = command.includes('ssh-repair') ? await onRepair() : state
    return {code: 0, output: lines.join('\n')}
  }}
}

const failedCheck = (args) => connectOverSsh({host: HOST, keyFile, renewKey: async () => {}, ...FAST,
  ...args}).then(() => assert.fail('SSH connected'), (error) => error)

const RUNNING = ['LISTENS freetvbox dropbear', 'BANNER SSH-2.0-dropbear_2025.88', 'HOST_SHELL works']

test('SSH that answers needs no repair and no look at the box', async (t) => {
  const port = await freePort()
  const server = await serve({port})
  t.after(server.close)
  const shell = boxWith({})
  await connectOverSsh({shell, host: HOST, keyFile, openSsh: opener(port), ...FAST})
  assert.deepEqual(shell.commands, [])
})

test('a closed port stops after two refusals, and the repair starts SSH', async (t) => {
  const port = await freePort()
  const tried = []
  let server
  const openSsh = async (access) => {
    tried.push(Boolean(server))
    return openSshShell({...access, port})
  }
  const shell = boxWith({state: ['BANNER'], onRepair: async () => {
    server = await serve({port})
    return ['SSH ready']
  }})
  await connectOverSsh({shell, host: HOST, keyFile, openSsh, renewKey: async () => {}, ...FAST})
  t.after(server.close)
  assert.deepEqual(tried, [false, false, true])
})

test('the host key of the server that held the port does not stop the try after the repair', async (t) => {
  const port = await freePort()
  const otherKey = await ensureSshKey({mac: '0c:56:5c:00:00:03', directory: path.join(folder, 'other')})
  const factory = await serve({port, key: `${otherKey}.pub`})
  let server
  const shell = boxWith({state: ['LISTENS box dropbear'], onRepair: async () => {
    await factory.close()
    server = await serve({port})
    return ['SSH stopped the box dropbear on port 22', 'SSH ready']
  }})
  const renewKey = async () => fs.rmSync(knownHostsFileFor(keyFile), {force: true})
  await connectOverSsh({shell, host: HOST, keyFile, openSsh: opener(port), renewKey, ...FAST})
  t.after(server.close)
})

test('each cause is named from the last error and the state of the box', async (t) => {
  const port = await freePort()
  const refused = {openSsh: opener(port)}
  const causeWith = async (args) => (await failedCheck(args)).sshCause
  assert.equal(await causeWith({...refused, shell: boxWith({state: ['BANNER']})}), 'not-running')
  assert.equal(await causeWith({...refused, shell: boxWith({state: ['LISTENS box sshd', 'BANNER SSH-2.0-x']})}),
    'port-taken')
  assert.equal(await causeWith({...refused, shell: boxWith({state: RUNNING})}), 'blocked')
  assert.equal(await causeWith({...refused, shell: {run: async () => { throw new Error('gone') }}}), 'unknown')
  const otherKey = await ensureSshKey({mac: '0c:56:5c:00:00:04', directory: path.join(folder, 'third')})
  const server = await serve({port, key: `${otherKey}.pub`})
  t.after(server.close)
  const renewKey = async () => fs.rmSync(knownHostsFileFor(keyFile), {force: true})
  assert.equal(await causeWith({...refused, renewKey, shell: boxWith({state: RUNNING})}), 'key-refused')
})

test('a login that cannot run a command keeps the exit code and the words', async (t) => {
  const port = await freePort()
  const server = await serve({port})
  t.after(server.close)
  const program = path.join(folder, String(port), 'bin/host-shell')
  fs.writeFileSync(program, '#!/bin/sh\necho "env: applet not found"\nexit 127\n', {mode: 0o755})
  const renewKey = async () => fs.rmSync(knownHostsFileFor(keyFile), {force: true})
  await renewKey()
  const error = await failedCheck({openSsh: opener(port), renewKey, shell: boxWith({state: RUNNING})})
  assert.equal(error.sshCause, 'commands-fail')
  assert.match(error.message, /the command ended with 127 \(env: applet not found\)/)
})

test('a silent port is tried three times, then the box is looked at', async () => {
  let tries = 0
  const timedOut = Object.assign(new Error('SSH failed.'),
    {cause: Object.assign(new Error('Timed out while waiting for handshake'), {level: 'client-timeout'})})
  const openSsh = async () => {
    tries += 1
    throw timedOut
  }
  assert.equal(await trySsh({host: HOST, keyFile, openSsh, pauseMs: 1}), timedOut)
  assert.equal(tries, 3)
})

test('the report holds the SSH lines, without the key, other output or addresses', async () => {
  const shell = boxWith({state: [...RUNNING, 'KEYS -rw------- 1 0 0 90 authorized_keys',
    'ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAA owner@computer', 'LOG Child connection from ...',
    'LOG peer 203.0.113.9 02:00:5e:10:20:30']})
  const error = await failedCheck({openSsh: async () => { throw new Error('closed') }, shell,
    readStage: async () => 'no-connection'})
  const report = JSON.stringify(await makeFailureReport({shell: null, fingerprint: {}, failedPart: 'SSH',
    reason: error.message, ssh: error.sshLines}))
  assert.match(report, /LISTENS freetvbox dropbear/)
  assert.match(report, /First try: no-connection: closed/)
  assert.doesNotMatch(report, /AAAA|owner@|203\.0\.113|02:00:5e/)
})

const answering = async (t, onSocket) => {
  const sockets = new Set()
  const server = net.createServer((socket) => {
    sockets.add(socket)
    socket.on('error', () => {})
    onSocket(socket)
  })
  await new Promise((resolve) => server.listen(0, HOST, resolve))
  t.after(() => {
    sockets.forEach((socket) => socket.destroy())
    server.close()
  })
  return server.address().port
}

test('the stage tells no connection, no banner and no login apart', async (t) => {
  const error = new Error('timed out')
  const stageAt = (port) => stageOf({error, host: HOST, port, timeoutMs: 200})
  assert.equal(await stageAt(await freePort()), 'no-connection')
  assert.equal(await stageAt(await answering(t, () => {})), 'no-banner')
  assert.equal(await stageAt(await answering(t, (socket) => socket.write('SSH-2.0-x\r\n'))), 'no-login')
  const hanging = Object.assign(new Error('x'), {cause: Object.assign(new Error('y'), {code: 'command-hangs'})})
  assert.equal(await stageOf({error: hanging}), 'commands-hang')
})

test('the cause looks at the commands of the box before it blames the way there', () => {
  const broken = ['LISTENS freetvbox dropbear', 'BANNER SSH-2.0-dropbear', 'HOST_SHELL fails']
  assert.equal(causeOf({stage: 'commands-hang', state: broken}), 'commands-hang')
  assert.equal(causeOf({stage: 'no-connection', state: broken}), 'commands-fail')
  assert.equal(causeOf({stage: 'no-connection', state: RUNNING}), 'blocked')
  assert.equal(causeOf({stage: 'no-banner', state: RUNNING}), 'no-banner')
  assert.equal(causeOf({stage: 'no-login', state: RUNNING}), 'no-login')
})

const blockedAt22 = async ({opensSecond, stage = 'no-connection', state = RUNNING}) => {
  const saved = []
  const shell = boxWith({state})
  const {run} = shell
  shell.run = async (command) => command.includes('open-second-port')
    ? (shell.commands.push(command), {code: 0, output: 'SSH second port ready'}) : run(command)
  const openSsh = async ({port}) => {
    if (port === SECOND_PORT && opensSecond) return {close: () => {}}
    throw new Error('timed out')
  }
  const error = await connectOverSsh({shell, host: HOST, keyFile, openSsh, renewKey: async () => {},
    readStage: async () => stage, savePort: async ({port}) => saved.push(port), ...FAST})
    .then(() => null, (reason) => reason)
  return {error, saved, used: (word) => shell.commands.some((command) => command.includes(word))}
}

test('the second port is saved only when it works, and is closed again when it does not', async () => {
  const open = await blockedAt22({opensSecond: true})
  assert.equal(open.error, null)
  assert.deepEqual(open.saved, [SECOND_PORT])
  assert.equal(open.used('close-second-port'), false)
  const shut = await blockedAt22({opensSecond: false})
  assert.equal(shut.error.sshCause, 'blocked')
  assert.deepEqual(shut.saved, [])
  assert.ok(shut.used('close-second-port'))
  const login = await blockedAt22({opensSecond: true, stage: 'no-login'})
  assert.equal(login.error.sshCause, 'no-login')
  assert.equal(login.used('second-port'), false)
})

test('a saved port is used first, and port 22 after a refusal there', async (t) => {
  const port = await freePort()
  const server = await serve({port})
  t.after(server.close)
  await saveSshPort({keyFile, port})
  t.after(() => fs.rmSync(path.join(path.dirname(keyFile), 'ssh-port')))
  const shell = await openSshShell({host: HOST, keyFile})
  assert.equal((await shell.run('echo here')).output, 'here')
  await server.close()
  const error = await openSshShell({host: HOST, keyFile}).catch((reason) => reason)
  assert.ok(!error.cause.message.endsWith(`:${port}`), error.cause.message)
})
