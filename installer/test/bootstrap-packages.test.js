import {test, beforeEach} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import crypto from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {embeddedPayloadModule} from '../src/payload.js'

const script = fs.readFileSync(new URL('../../alpine/fetch-bootstrap-packages.sh', import.meta.url),
  'utf8')
const FILES = {
  apk_tools: {payloadName: 'data/apk-tools-static.apk', data: Buffer.from('apk tools\n')},
  keys: {payloadName: 'data/alpine-keys.apk', data: Buffer.from('keys\n')},
  ca_bundle: {payloadName: 'data/ca-certificates-bundle.apk', data: Buffer.from([0, 255, 10, 13])},
}

let sandbox

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex')
const inSandbox = (...parts) => path.join(sandbox, ...parts)
const nameOf = (key) => new RegExp(`^${key}=(.+)$`, 'm').exec(script)[1]

const fakeCurl = `#!/bin/sh
while [ $# -gt 0 ]; do
  case "$1" in -o) out=$2; shift ;; https:*) url=$1 ;; esac
  shift
done
echo "$url" >> "$SANDBOX/calls"
file=$SANDBOX/served/\${url##*/}
[ -f "$file" ] || { echo "curl: (22) 404" >&2; exit 22; }
cp "$file" "$out"
`

const pin = ({text, key, value}) => {
  const line = new RegExp(`^${key}=.*$`, 'm')
  assert.match(text, line, `${key} is pinned`)
  return text.replace(line, `${key}=${value}`)
}

const serve = (name, data) => fs.writeFileSync(inSandbox('served', name), data)

const makeCheckout = ({payload}) => {
  for (const folder of ['alpine', 'bin', 'served']) fs.mkdirSync(inSandbox(folder))
  const hashes = Object.entries(FILES).map(([key, {data}]) => [`${key}_sha256`, sha256(data)])
  const text = [...hashes, ['published_sha256', sha256(payload)]]
    .reduce((source, [key, value]) => pin({text: source, key, value}), script)
  fs.writeFileSync(inSandbox('alpine/fetch-bootstrap-packages.sh'), text)
  fs.writeFileSync(inSandbox('bin/curl'), fakeCurl, {mode: 0o755})
}

const publishedPayload = (changes = {}) => {
  const files = Object.fromEntries(Object.entries(FILES)
    .map(([key, {payloadName, data}]) => [payloadName, changes[key] ?? data]))
  return embeddedPayloadModule({manifest: {files: {}}, files})
}

const run = () => spawnSync('sh', [inSandbox('alpine/fetch-bootstrap-packages.sh')], {
  encoding: 'utf8', env: {PATH: `${inSandbox('bin')}:${process.env.PATH}`, SANDBOX: sandbox}})

const calls = () => fs.readFileSync(inSandbox('calls'), 'utf8').trim().split('\n')
const outFolder = () => inSandbox('third-party/alpine-v3.25')
const paths = () => Object.keys(FILES).map((key) => `third-party/alpine-v3.25/${nameOf(key)}`)

beforeEach(() => {
  sandbox = fs.mkdtempSync(path.join(os.tmpdir(), 'bootstrap-packages-'))
})

test('a clean checkout gets the pinned packages when the Alpine mirror dropped them', () => {
  const payload = publishedPayload()
  makeCheckout({payload})
  serve('freetvbox-installer-payload.js', payload)
  serve(nameOf('keys'), FILES.keys.data)
  const {status, stdout, stderr} = run()
  assert.equal(status, 0, stderr)
  assert.equal(stdout, `${paths().join(' ')}\n`)
  for (const [key, {data}] of Object.entries(FILES)) {
    assert.deepEqual(fs.readFileSync(path.join(outFolder(), nameOf(key))), data)
  }
  const published = calls().filter((url) => url.startsWith('https://github.com/'))
  assert.deepEqual(published, ['https://github.com/furey/freetvbox/releases/download/v1.0.0/' +
    'freetvbox-installer-payload.js'])
  assert.deepEqual(fs.readdirSync(outFolder()).sort(), Object.keys(FILES).map(nameOf).sort())
})

test('packages on the mirror need no published payload', () => {
  makeCheckout({payload: publishedPayload()})
  for (const [key, {data}] of Object.entries(FILES)) serve(nameOf(key), data)
  assert.equal(run().status, 0)
  assert.ok(calls().every((url) => url.startsWith('https://dl-cdn.alpinelinux.org/')))
})

test('a published payload with another checksum is refused', () => {
  makeCheckout({payload: publishedPayload()})
  serve('freetvbox-installer-payload.js', publishedPayload({keys: Buffer.from('other\n')}))
  const {status, stdout, stderr} = run()
  assert.notEqual(status, 0)
  assert.equal(stdout, '')
  assert.match(stderr, /freetvbox-installer-payload\.js does not match its pinned SHA-256/)
  assert.deepEqual(fs.readdirSync(outFolder()), [])
})

test('a package with another checksum is refused, from the mirror and from the payload', () => {
  const payload = publishedPayload({apk_tools: Buffer.from('other\n')})
  makeCheckout({payload})
  serve('freetvbox-installer-payload.js', payload)
  assert.match(run().stderr, /apk-tools-static\S+ does not match its pinned SHA-256/)
  serve(nameOf('apk_tools'), Buffer.from('other\n'))
  fs.rmSync(outFolder(), {recursive: true})
  assert.match(run().stderr, /apk-tools-static\S+ does not match its pinned SHA-256/)
})

test('no source at all stops the build', () => {
  makeCheckout({payload: publishedPayload()})
  const {status, stdout, stderr} = run()
  assert.notEqual(status, 0)
  assert.equal(stdout, '')
  assert.match(stderr, /could not download/)
})
