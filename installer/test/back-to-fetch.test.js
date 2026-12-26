import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {canGoBackToFetch, goBackToFetch, returnStateCommand} from '../src/back-to-fetch.js'

const MAC = '02:00:00:00:00:40'
const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const HOOKED = `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`
const IMPORTED = 'tmp/sda1/freetvbox/alpine/recordings/Imported'
const WITH_FILES = {installed: true, files: {'root/freetvbox/boot.sh': '',
  'root/freetvbox/pending': '', 'root/freetvbox/memconfig.original': STOCK}}

const pretendRoot = ({cmdline, files, isMounted}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'back-to-fetch-'))
  const all = {'proc/cmdline': cmdline, ...files,
    'proc/mounts': isMounted ? '/dev/sda1 /tmp/sda1 xfs rw 0 0\n' : ''}
  for (const [name, text] of Object.entries(all)) {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text)
  }
  return root
}

const pretendBox = ({runlevel = '4', memconfig = STOCK, installed = false, second = runlevel,
  isWriteLost = false, isMemconfigHit = false, legacy = 'current', files = {}, isMounted = true,
  cmdline = `rw runlevel=4 ${STOCK}\n`} = {}) => {
  const root = pretendRoot({cmdline, files, isMounted})
  const copies = [{RUNLEVEL: runlevel, MEMCONFIG: memconfig}, {RUNLEVEL: second, MEMCONFIG: memconfig}]
  const state = {copies, writes: [], restarts: 0, closed: 0}
  const run = async (command) => {
    if (command === returnStateCommand()) {
      const {status, stdout} = spawnSync('sh', ['-c', returnStateCommand({root})], {encoding: 'utf8'})
      return {code: status, output: stdout}
    }
    if (command.includes('/sys/class/net/eth0/address')) {
      return {code: 0, output: [MAC, '1.0.1832', 'runlevel=4', '4', 'x', '1',
        installed ? 'installed' : 'absent', legacy, 'current', '192.0.2.40'].join('\n@@\n')}
    }
    const [, copy] = /^strings \/dev\/mmcblk0p([12]) /.exec(command) ?? []
    if (copy) {
      return {code: 0, output: Object.entries(copies[copy - 1])
        .map(([name, value]) => `${name}=${value}`).join('\n')}
    }
    const [, name, value] = /-env (\w+) '([^']*)'/.exec(command) ?? []
    if (name) {
      state.writes.push([name, value])
      if (!isWriteLost) copies.forEach((entry) => { entry[name] = value })
      if (isMemconfigHit) copies.forEach((entry) => { entry.MEMCONFIG = 'vmalloc=1m' })
      return {code: 0, output: 'congratulation, ok'}
    }
    if (command.includes('reboot')) state.restarts += 1
    return {code: 0, output: ''}
  }
  const shell = {run, close: () => { state.closed += 1 }}
  const found = {installed, legacyHome: legacy === 'legacy', legacyData: false}
  return {state, connect: async () => shell, isOffered: () => canGoBackToFetch({shell, found})}
}

test('a stock box in Service Mode gets one setting for Fetch, then restarts', async () => {
  const {state, connect} = pretendBox()
  assert.deepEqual(await goBackToFetch({host: 'h', mac: MAC, connect}), {isRestarting: true})
  assert.deepEqual(state.writes, [['RUNLEVEL', '1']])
  assert.deepEqual(state.copies.map(({MEMCONFIG}) => MEMCONFIG), [STOCK, STOCK])
  assert.deepEqual([state.restarts, state.closed], [1, 1])
})

test('a box in Service Mode with the files of a stopped install gets the same one setting', async () => {
  const {state, connect, isOffered} = pretendBox(WITH_FILES)
  assert.equal(await isOffered(), true)
  await goBackToFetch({host: 'h', mac: MAC, connect})
  assert.deepEqual([state.writes, state.restarts], [[['RUNLEVEL', '1']], 1])
  assert.deepEqual(state.copies, Array(2).fill({RUNLEVEL: '1', MEMCONFIG: STOCK}))
})

const withFile = (name, text = '') => ({...WITH_FILES, files: {...WITH_FILES.files, [name]: text}})

for (const [name, options] of [
  ['that runs Freetvbox', {...WITH_FILES, cmdline: `rw runlevel=4 ${HOOKED}\n`}],
  ['that still has the hook in its start-up settings', {...WITH_FILES, memconfig: HOOKED}],
  ['with an unfinished uninstall', withFile('root/freetvbox/uninstall/requested')],
  ['whose Fetch recordings are in the Freetvbox folder', withFile(`${IMPORTED}/Harbour Street.ts`)],
  ['with a hard drive that isn\'t mounted', {...WITH_FILES, isMounted: false}],
  ['whose start-up setting isn\'t the saved one', withFile('root/freetvbox/memconfig.original', `${STOCK} x`)],
  ['with no saved start-up setting', {installed: true, files: {'root/freetvbox/boot.sh': ''}}],
  ['with the old folder', {...WITH_FILES, legacy: 'legacy'}]]) {
  test(`a box ${name} is neither offered the way back nor changed`, async () => {
    const {state, connect, isOffered} = pretendBox(options)
    assert.equal(await isOffered(), false)
    await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), ({advice}) => /^Nothing was changed\./.test(advice))
    assert.deepEqual([state.writes, state.restarts, state.closed], [[], 0, 1])
  })
}

test('a write that touches the other setting never restarts the box', async () => {
  const {state, connect} = pretendBox({...WITH_FILES, isMemconfigHit: true})
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), /changed during the write/)
  assert.equal(state.restarts, 0)
})

for (const [name, options, mac] of [
  ['whose two copies differ', {second: '1'}], ['that is not in Service Mode', {runlevel: '1'}],
  ['with a changed start-up setting', {memconfig: `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`}],
  ['that is another one', {}, '02:00:00:00:00:41']]) {
  test(`a box ${name} is not changed`, async () => {
    const {state, connect} = pretendBox(options)
    await assert.rejects(goBackToFetch({host: 'h', mac: mac ?? MAC, connect}))
    assert.deepEqual([state.writes, state.restarts, state.closed], [[], 0, 1])
  })
}

test('a setting that reads back wrong never restarts the box', async () => {
  const {state, connect} = pretendBox({isWriteLost: true})
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), /reads back differently/)
  assert.equal(state.restarts, 0)
})
