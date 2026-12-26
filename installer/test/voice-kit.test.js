import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import {installVoiceKit, verifyVoiceKit, boxInstallCommand, VOICE_KIT_FILES, VOICE_KIT_TAG}
  from '../src/voice-kit.js'

const {privateKey, publicKey} = crypto.generateKeyPairSync('ed25519')
const keyHex = publicKey.export({format: 'der', type: 'spki'}).subarray(12).toString('hex')
const descriptorOf = (fields = {}) => JSON.stringify({product: 'freetvbox-voice-kit',
  tag: VOICE_KIT_TAG, files: VOICE_KIT_FILES.map((name) =>
    ({name, sha256: 'a'.repeat(64), bytes: 10})), ...fields})
const sign = (text) => crypto.sign(null, Buffer.from(text), privateKey).toString('hex')

const shellOf = ({bluetooth = true, source = '', installCode = 0} = {}) => {
  const commands = []
  return {
    commands,
    run: async (command) => {
      commands.push(command)
      if (command.includes('hybroad/share/bluetooth')) {
        return {code: 0, output: bluetooth ? 'BLUETOOTH\n' : ''}
      }
      if (command.includes('update.source')) return {code: 0, output: source}
      return {code: installCode, output: ''}
    },
  }
}

const fetchOf = (descriptor, signature) => async (url) => ({
  ok: true,
  text: async () => (url.endsWith('.json') ? descriptor : signature),
})

test('a signed kit with every file verifies', () => {
  const descriptor = descriptorOf()
  assert.equal(verifyVoiceKit({descriptor, signatureHex: sign(descriptor), updateKeyHex: keyHex})
    .tag, VOICE_KIT_TAG)
})

test('a kit signed by another key, or with a missing file, is rejected', () => {
  const descriptor = descriptorOf()
  const other = crypto.generateKeyPairSync('ed25519').privateKey
  const foreign = crypto.sign(null, Buffer.from(descriptor), other).toString('hex')
  assert.equal(verifyVoiceKit({descriptor, signatureHex: foreign, updateKeyHex: keyHex}), null)
  const short = descriptorOf({files: [{name: 'freetvbox-voice', sha256: 'a'.repeat(64), bytes: 1}]})
  assert.equal(verifyVoiceKit({descriptor: short, signatureHex: sign(short), updateKeyHex: keyHex}),
    null)
})

test('the box command checks every hash before the kit moves into place', () => {
  const kit = JSON.parse(descriptorOf())
  const command = boxInstallCommand({base: 'http://192.168.1.60:8000', kit})
  assert.match(command, /http:\/\/192\.168\.1\.60:8000\/download\/voice-kit-1\/tokens\.txt/)
  assert.ok(command.indexOf('sha256sum -c') < command.indexOf('mv /tmp/sda1'))
})

test('the box update source is used when present', async () => {
  const descriptor = descriptorOf()
  const shell = shellOf({source: 'http://192.168.1.60:8000\n'})
  const result = await installVoiceKit({shell, updateKeyHex: keyHex,
    fetchImpl: fetchOf(descriptor, sign(descriptor))})
  assert.deepEqual(result, {installed: VOICE_KIT_TAG})
  assert.match(shell.commands.at(-1), /192\.168\.1\.60:8000\/download\/voice-kit-1/)
})

test('a box without Bluetooth, or no network, skips quietly', async () => {
  assert.deepEqual(await installVoiceKit({shell: shellOf({bluetooth: false}), updateKeyHex: keyHex}),
    {skipped: 'no-bluetooth'})
  const offline = async () => { throw new Error('offline') }
  assert.deepEqual(await installVoiceKit({shell: shellOf(), updateKeyHex: keyHex,
    fetchImpl: offline}), {skipped: 'offline'})
})
