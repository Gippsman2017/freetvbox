import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {installGameArt, verifyGameArt, finishPackCommand, GAME_ART_STAGING, GAME_ART_ROOT}
  from '../src/game-art.js'

const TAG = 'game-art-1a2b3c4d'
const {privateKey, publicKey} = crypto.generateKeyPairSync('ed25519')
const keyHex = publicKey.export({format: 'der', type: 'spki'}).subarray(12).toString('hex')
const sign = (text) => crypto.sign(null, Buffer.from(text), privateKey).toString('hex')
const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex')
const art = {
  'covers-snake-plate.jpg': Buffer.from('snake plate'),
  'tiles-tennis.jpg': Buffer.from('tennis tile'),
}
const descriptorOf = (fields = {}) => JSON.stringify({product: 'freetvbox-game-art', tag: TAG,
  files: Object.entries(art).map(([name, data]) => ({name, sha256: sha256(data),
    bytes: data.length})), ...fields})

const shellOf = ({onBox = ''} = {}) => {
  const commands = []
  const uploads = []
  return {
    commands,
    uploads,
    run: async (command) => {
      commands.push(command)
      if (command.includes('kit.tag')) return {code: 0, output: onBox}
      if (command.includes('update.source')) return {code: 0, output: ''}
      return {code: 0, output: ''}
    },
    upload: async ({path: target, data}) => { uploads.push({target, data}) },
  }
}

const serverOf = ({descriptor = descriptorOf(), served = art} = {}) => {
  const requests = []
  const fetchImpl = async (url) => {
    requests.push(url)
    const name = url.split('/').pop()
    if (name === 'game-art.json') return {ok: true, text: async () => descriptor}
    if (name === 'game-art.sig') return {ok: true, text: async () => sign(descriptor)}
    const data = served[name]
    return data ? {ok: true, arrayBuffer: async () => data} : {ok: false, status: 404}
  }
  return {requests, fetchImpl}
}

const cacheDir = () => fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-art-'))
const install = async ({shell = shellOf(), server = serverOf(), cache, env = {}} = {}) =>
  installGameArt({shell, tag: TAG, updateKeyHex: keyHex, env,
    cacheDir: cache || await cacheDir(), fetchImpl: server.fetchImpl})

test('a signed pack for the payload tag verifies', () => {
  const descriptor = descriptorOf()
  assert.equal(verifyGameArt({descriptor, signatureHex: sign(descriptor), updateKeyHex: keyHex,
    tag: TAG}).tag, TAG)
})

test('another key, another tag or an unsafe file name is rejected', () => {
  const descriptor = descriptorOf()
  const other = crypto.generateKeyPairSync('ed25519').privateKey
  const foreign = crypto.sign(null, Buffer.from(descriptor), other).toString('hex')
  assert.equal(verifyGameArt({descriptor, signatureHex: foreign, updateKeyHex: keyHex, tag: TAG}),
    null)
  assert.equal(verifyGameArt({descriptor, signatureHex: sign(descriptor), updateKeyHex: keyHex,
    tag: 'game-art-ffffffff'}), null)
  const unsafe = descriptorOf({files: [{name: '../boot.sh', sha256: 'a'.repeat(64), bytes: 1}]})
  assert.equal(verifyGameArt({descriptor: unsafe, signatureHex: sign(unsafe), updateKeyHex: keyHex,
    tag: TAG}), null)
})

test('the pre-fetch uploads every file, then kit.tag, then moves the pack into place', async () => {
  const shell = shellOf()
  const result = await install({shell})
  assert.deepEqual(result, {installed: TAG})
  assert.deepEqual(shell.uploads.map(({target}) => path.basename(target)),
    [...Object.keys(art), 'kit.tag'])
  assert.ok(shell.uploads.every(({target}) => target.startsWith(`${GAME_ART_STAGING}/`)))
  assert.equal(shell.uploads.at(-1).data.toString(), `${TAG}\n`)
  assert.equal(shell.commands.at(-1), finishPackCommand({tag: TAG}))
  assert.match(finishPackCommand({tag: TAG}), new RegExp(`mv ${GAME_ART_STAGING} ${GAME_ART_ROOT}/${TAG}`))
})

test('a file that fails its hash leaves the box untouched', async () => {
  const shell = shellOf()
  const server = serverOf({served: {...art, 'tiles-tennis.jpg': Buffer.from('tennis tilf')}})
  const result = await install({shell, server})
  assert.deepEqual(result, {skipped: 'download-failed'})
  assert.equal(shell.uploads.length, 0)
})

test('a second run reuses the files already downloaded and fetches a damaged one again',
  async () => {
    const cache = await cacheDir()
    await install({cache})
    const folder = path.join(cache, TAG)
    await fs.writeFile(path.join(folder, 'tiles-tennis.jpg'), 'half a fil')
    const server = serverOf()
    const result = await install({cache, server})
    assert.deepEqual(result, {installed: TAG})
    const files = server.requests.filter((url) => url.endsWith('.jpg'))
    assert.deepEqual(files.map((url) => url.split('/').pop()), ['tiles-tennis.jpg'])
  })

test('a pack already on the box is kept with no download', async () => {
  const server = serverOf()
  const result = await install({shell: shellOf({onBox: `${TAG}\n`}), server})
  assert.deepEqual(result, {installed: TAG, kept: true})
  assert.equal(server.requests.length, 0)
})

test('offline, or with no tag in the payload, the install carries on without the pack', async () => {
  const offline = {fetchImpl: async () => ({ok: false, status: 503}), requests: []}
  assert.deepEqual(await install({server: offline}), {skipped: 'offline'})
  assert.deepEqual(await installGameArt({shell: shellOf(), tag: undefined, updateKeyHex: keyHex}),
    {skipped: 'no-tag'})
})

test('FREETVBOX_RELEASES points the pre-fetch at a LAN mirror', async () => {
  const server = serverOf()
  await install({server, env: {FREETVBOX_RELEASES: 'http://192.168.1.60:8000/'}})
  assert.ok(server.requests.every((url) =>
    url.startsWith(`http://192.168.1.60:8000/download/${TAG}/`)))
})
