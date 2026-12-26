import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {OFFLINE_MESSAGE, bootstrapAlpine, mirrorUrls, requireInternet} from '../src/alpine.js'
import {install} from '../src/install.js'
import {PACKAGES_NOT_UPDATED, packagesNotice} from '../src/finish-words.js'

const shellSaying = (output, code = 0) => ({run: async () => ({code, output})})

test('a build that kept the installed packages says so in the result', async () => {
  const kept = await bootstrapAlpine({timezone: 'Australia/Sydney', shell: shellSaying(
    'BOOTSTRAP NOT_UPDATED no Alpine mirror answered\nBOOTSTRAP DONE 3.25.1')})
  assert.deepEqual(kept, {isUpdated: false})
  assert.equal(packagesNotice(kept), PACKAGES_NOT_UPDATED)
  assert.match(PACKAGES_NOT_UPDATED, /not updated/)
  const updated = await bootstrapAlpine({shell: shellSaying('BOOTSTRAP DONE 3.25.1')})
  assert.deepEqual(updated, {isUpdated: true})
  assert.equal(packagesNotice(updated), '')
  assert.equal(packagesNotice(), '')
})

test('a damaged file stops the build, and the advice is to connect the box', async () => {
  const shell = shellSaying('BOOTSTRAP STOP damaged file on the box: /usr/bin/tvheadend')
  await assert.rejects(bootstrapAlpine({shell}), (error) => {
    assert.match(error.message, /damaged file on the box: \/usr\/bin\/tvheadend$/)
    assert.match(error.advice, /^Connect the box to the internet/)
    return true
  })
})

test('a build that prints DONE but fails is still a failure', async () => {
  await assert.rejects(bootstrapAlpine({shell: shellSaying('BOOTSTRAP DONE 3.25.1', 1)}),
    /Building Alpine failed/)
})

test('a box that reaches no mirror gets the way back while the boot settings are unconfirmed', async () => {
  const shell = shellSaying('BOOTSTRAP STOP no Alpine mirror worked over HTTPS (is the box online?)')
  const adviceFor = (isUnconfirmed) => bootstrapAlpine({shell, isUnconfirmed})
    .then(assert.fail, ({message, advice}) => {
      assert.equal(message, 'The box couldn\'t download from any Alpine server.')
      return advice
    })
  assert.match(await adviceFor(true), /switch the box off and on at the wall/)
  assert.doesNotMatch(await adviceFor(false), /at the wall/)
})

const script = fs.readFileSync(new URL('../../alpine/bootstrap-alpine.sh', import.meta.url))
const payload = {manifest: {files: {}}, home: {}, data: {'bootstrap-alpine.sh': script}, welcome: {},
  copy: {}}
const offline = async () => { throw new TypeError('fetch failed') }

const makeShell = ({hasAlpine = false} = {}) => {
  const commands = []
  return {commands, close: () => commands.push('close'), run: async (command) => {
    commands.push(command)
    return {code: 0, output: hasAlpine ? 'ALPINE' : ''}
  }}
}

const makeUi = ({isInteractive = false, answer = false} = {}) => {
  const asked = []
  return {asked, interactive: () => isInteractive, warn: () => {}, info: () => {}, line: () => {},
    title: () => {}, table: () => {}, step: async (_label, action) => action(),
    confirm: async (question) => { asked.push(question); return answer }}
}

const storage = {ok: true, freeGb: 800, sizeGb: 931, oldRecordings: 0}
const needsInternet = (more) => requireInternet({shell: makeShell(), ui: makeUi(), storage, payload,
  fetchImpl: offline, ...more})

test('the mirrors to check are the ones that the box script uses', () => {
  assert.deepEqual(mirrorUrls(script), [
    'https://dl-cdn.alpinelinux.org/alpine/v3.25/main/armv7/APKINDEX.tar.gz',
    'https://mirror.aarnet.edu.au/pub/alpine/v3.25/main/armv7/APKINDEX.tar.gz',
    'https://mirrors.dotsrc.org/alpine/v3.25/main/armv7/APKINDEX.tar.gz'])
  assert.deepEqual(mirrorUrls(undefined), [])
})

test('any reply from any mirror is enough, even an error page', async () => {
  const fetchImpl = async (url) => url.includes('dotsrc') ? {ok: false, status: 503} : offline()
  await needsInternet({fetchImpl})
})

test('no reply from every mirror stops, and the advice has the way past', async () => {
  await assert.rejects(needsInternet(), (error) => {
    assert.equal(error.message, OFFLINE_MESSAGE)
    assert.match(error.advice, /^Nothing was changed\./)
    assert.match(error.advice, /--skip-internet-check\.$/)
    return true
  })
  await needsInternet({ignore: true})
})

test('a person at the screen can go on without the internet check', async () => {
  const ui = makeUi({isInteractive: true, answer: true})
  await needsInternet({ui})
  assert.equal(ui.asked.length, 1)
  await assert.rejects(needsInternet({ui: makeUi({isInteractive: true})}), /can't reach/)
})

test('a box that already has Alpine needs no internet, but one with a new drive does', async () => {
  const shell = makeShell({hasAlpine: true})
  await needsInternet({shell})
  assert.match(shell.commands[0], /alpine\/lib\/apk\/db\/installed/)
  await assert.rejects(needsInternet({shell, storage: {drive: {}}}), /can't reach/)
})

test('an install without internet stops before it changes the box', async () => {
  const shell = makeShell()
  const look = async () => ({mac: '02:00:00:00:00:40', firmware: {id: 'x', name: 'Known'}, tuners: 4,
    hashes: {}, phoenix: null, storage, identity: {model: 'M616T', chips: ['brcm,bcm7439b0'],
      boltVersion: '1', factoryVersion: '1.0.1832', tuners: 4}})
  await assert.rejects(install({host: 'box', ui: makeUi(), options: {chosen: null}, look,
    connect: async () => shell, readPayload: async () => payload, fetchImpl: offline}), /can't reach/)
  assert.equal(shell.commands.length, 2)
  assert.match(shell.commands[0], /^\[ -f .* \] && echo ALPINE/)
  assert.equal(shell.commands[1], 'close')
})
