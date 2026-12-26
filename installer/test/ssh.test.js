import {test, before, after} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import {openSshShell, knownHostsFileFor} from '../src/ssh.js'
import {ensureSshKey} from '../src/ssh-key.js'
import {newHostKey, startSshServer, temporaryFolder} from './ssh-server-fixture.js'

let folder
let keyFile
let server
const ed25519 = newHostKey()
const ecdsa = newHostKey('ecdsa', {bits: 256})
const authorised = () => fs.readFileSync(`${keyFile}.pub`)
const open = (options = {}) => openSshShell({host: '127.0.0.1', port: server.port, keyFile,
  ...options})

before(async () => {
  folder = temporaryFolder()
  keyFile = await ensureSshKey({mac: '0c:56:5c:00:00:01', directory: path.join(folder, 'box')})
  server = await startSshServer({folder, hostKeys: [ed25519, ecdsa], authorised})
})

after(async () => {
  await server.close()
  fs.rmSync(folder, {recursive: true})
})

test('a command returns its exit code and its output with errors mixed in', async () => {
  const shell = await open()
  assert.deepEqual(await shell.run('echo "a b"; echo oops >&2; exit 7'),
    {code: 7, output: 'a b\noops'})
})

test('quotes in a command reach the box unchanged', async () => {
  const shell = await open()
  assert.equal((await shell.run(`printf '%s' "it's \\$HOME é"`)).output, `it's $HOME é`)
})

test('a large file goes up and comes back the same', async () => {
  const shell = await open()
  const data = crypto.randomBytes(9 * 1024 * 1024)
  const target = path.join(folder, 'large file.bin')
  assert.equal(await shell.upload({data, path: target, mode: '755'}),
    crypto.createHash('md5').update(data).digest('hex'))
  assert.equal(fs.statSync(target).mode & 0o777, 0o755)
  assert.equal(fs.existsSync(`${target}.part`), false)
  assert.ok((await shell.download(target)).equals(data))
})

test('an empty file goes up', async () => {
  const shell = await open()
  const target = path.join(folder, 'empty')
  await shell.upload({data: Buffer.alloc(0), path: target})
  assert.equal(fs.statSync(target).size, 0)
})

test('a file that cannot be moved into place is a failed upload', async () => {
  const mv = path.join(folder, 'bin/mv')
  fs.writeFileSync(mv, '#!/bin/sh\nexit 1\n', {mode: 0o755})
  const shell = await open()
  const target = path.join(folder, 'favourites.txt')
  const sent = shell.upload({data: Buffer.from('a\t1\tOne\n'), path: target})
  await assert.rejects(sent.finally(() => fs.rmSync(mv)), /arrived damaged/)
  assert.equal(fs.existsSync(target), false)
})

test('a missing file gives an error, not an empty file', async () => {
  const shell = await open()
  await assert.rejects(shell.download(path.join(folder, 'none')), /Could not read/)
})

test('a command that runs too long is stopped', async () => {
  const shell = await open()
  await assert.rejects(shell.run('sleep 30', {timeoutMs: 1500}), /Timed out running "sleep 30"/)
})

test('a connection that drops in a command gives code 255', async () => {
  const shell = await open()
  const marker = path.join(folder, 'started')
  const running = shell.run(`echo begun; touch '${marker}'; exec sleep 30`)
  while (!fs.existsSync(marker)) await new Promise((resolve) => setTimeout(resolve, 20))
  server.dropClients()
  const {code, output} = await running
  assert.equal(code, 255)
  assert.equal(output, 'begun')
})

test('no server gives a connect error', async () => {
  const other = await startSshServer({folder, hostKeys: [ed25519], authorised})
  await other.close()
  await assert.rejects(open({port: other.port}), {code: 'connect'})
})

test('a key the box does not hold gives a connect error', async () => {
  const stranger = await ensureSshKey({mac: '0c:56:5c:00:00:02',
    directory: path.join(folder, 'stranger')})
  await assert.rejects(open({keyFile: stranger}), {code: 'connect'})
})

test('the first connection saves the host key and a changed one is refused', async () => {
  const directory = path.join(folder, 'pinned')
  fs.cpSync(path.dirname(keyFile), directory, {recursive: true})
  const pinned = path.join(directory, 'id_ed25519')
  fs.rmSync(knownHostsFileFor(pinned), {force: true})
  const first = await startSshServer({folder, hostKeys: [ed25519], authorised})
  await open({port: first.port, keyFile: pinned})
  const saved = fs.readFileSync(knownHostsFileFor(pinned), 'utf8')
  assert.match(saved, new RegExp(`^\\[127\\.0\\.0\\.1\\]:${first.port} ssh-ed25519 \\S+\\n$`))
  await open({port: first.port, keyFile: pinned})
  await first.close()
  const second = await startSshServer({folder, hostKeys: [newHostKey()], authorised,
    port: first.port})
  await assert.rejects(open({port: first.port, keyFile: pinned}),
    {code: 'host-key', message: /host key of the box at 127\.0\.0\.1 changed/})
  assert.equal(fs.readFileSync(knownHostsFileFor(pinned), 'utf8'), saved)
  await second.close()
})

test('a host key of the saved type is used when the box has more than one', async () => {
  const directory = path.join(folder, 'typed')
  fs.cpSync(path.dirname(keyFile), directory, {recursive: true})
  const typed = path.join(directory, 'id_ed25519')
  const [type, key] = ecdsa.public.split(' ')
  fs.writeFileSync(knownHostsFileFor(typed), `[127.0.0.1]:${server.port} ${type} ${key}\n`)
  assert.equal((await (await open({keyFile: typed})).run('echo ok')).output, 'ok')
})

test('a refused key carries the reason that the connection code reads', async () => {
  const other = await ensureSshKey({mac: '0c:56:5c:00:00:02', directory: path.join(folder, 'other')})
  await assert.rejects(open({keyFile: other}),
    (error) => error.code === 'connect' && error.cause.level === 'client-authentication')
})
