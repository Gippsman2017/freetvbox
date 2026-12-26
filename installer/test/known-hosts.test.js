import {test, beforeEach, afterEach} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import {acceptHostKey, hostKeyTypes} from '../src/known-hosts.js'
import {knownHostsFileFor} from '../src/ssh.js'
import {newHostKey, temporaryFolder} from './ssh-server-fixture.js'

const wireKey = ({public: text}) => Buffer.from(text.split(' ')[1], 'base64')
const key = wireKey(newHostKey())
const otherKey = wireKey(newHostKey())
const ecdsaKey = wireKey(newHostKey('ecdsa', {bits: 256}))
let folder
let file
const accept = (options) => acceptHostKey({file, host: '192.168.1.5', port: 22, key, ...options})

beforeEach(() => {
  folder = temporaryFolder()
  file = path.join(folder, 'known_hosts')
})

afterEach(() => fs.rmSync(folder, {recursive: true}))

test('each box keeps its SSH host key next to its login key', () => {
  assert.equal(knownHostsFileFor(path.join('boxes', '0c-56', 'id_ed25519')),
    path.join('boxes', '0c-56', 'known_hosts'))
})

test('a new host is accepted once and saved in the OpenSSH form', () => {
  assert.equal(accept(), true)
  assert.equal(accept(), true)
  assert.equal(fs.readFileSync(file, 'utf8'),
    `192.168.1.5 ssh-ed25519 ${key.toString('base64')}\n`)
  assert.equal(fs.statSync(file).mode & 0o777, 0o600)
})

test('a changed key is refused, of the same type or another', () => {
  accept()
  assert.equal(accept({key: otherKey}), false)
  assert.equal(accept({key: ecdsaKey}), false)
  assert.deepEqual(hostKeyTypes({file, host: '192.168.1.5', port: 22}), ['ssh-ed25519'])
})

test('the same box at a new address is accepted', () => {
  accept()
  assert.equal(accept({host: '192.168.1.6'}), true)
})

test('a hashed line from OpenSSH is matched', () => {
  const salt = crypto.randomBytes(20)
  const hash = crypto.createHmac('sha1', salt).update('192.168.1.5').digest('base64')
  fs.writeFileSync(file, `|1|${salt.toString('base64')}|${hash} ssh-ed25519 ` +
    `${key.toString('base64')}\n`)
  assert.equal(accept({key: otherKey}), false)
  assert.equal(accept(), true)
})

test('a line that cannot be read stops the connection', () => {
  for (const line of ['192.168.1.5', '192.168.1.5 ssh-ed25519 AAAA', '@revoked * ssh-rsa AAAA']) {
    fs.writeFileSync(file, `${line}\n`)
    assert.throws(() => accept(), /cannot be read/)
  }
})
