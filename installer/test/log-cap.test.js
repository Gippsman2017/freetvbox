import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {mkdirSync, mkdtempSync, readFileSync, statSync, writeFileSync, existsSync} from 'node:fs'
import {tmpdir} from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..',
  'freetvboxd', 'log-cap.sh')
const KILOBYTE = 1024

const sandbox = () => {
  const root = mkdtempSync(path.join(tmpdir(), 'log-cap-'))
  const data = path.join(root, 'data')
  const home = path.join(root, 'home')
  for (const dir of ['alpine/var/lib/tvheadend', 'alpine/var/lib/minidlna', 'alpine/var/log/minidlna'])
    mkdirSync(path.join(data, dir), {recursive: true})
  mkdirSync(home)
  return {data, home, root}
}

const fill = (file, kilobytes) => writeFileSync(file, 'x'.repeat(kilobytes * KILOBYTE))
const runCap = ({data, home, root}) => execFileSync('sh', [script, 'run'], {
  env: {...process.env, FREETVBOX_DATA: data, FREETVBOX_HOME: home,
    FREETVBOX_LOG_CAP_PID: path.join(root, 'pid')}})

test('a log over its cap is copied to .1 and emptied', () => {
  const box = sandbox()
  const wifi = path.join(box.data, 'wifi.log')
  fill(wifi, 300)
  runCap(box)
  assert.equal(statSync(wifi).size, 0)
  assert.equal(statSync(`${wifi}.1`).size, 300 * KILOBYTE)
})

test('a log under its cap is left alone', () => {
  const box = sandbox()
  const dhcp = path.join(box.home, 'dhcp.log')
  fill(dhcp, 200)
  runCap(box)
  assert.equal(statSync(dhcp).size, 200 * KILOBYTE)
  assert.equal(existsSync(`${dhcp}.1`), false)
})

test('each log has its own cap', () => {
  const box = sandbox()
  const tvheadend = path.join(box.data, 'alpine/var/lib/tvheadend/tvheadend.log')
  const daemon = path.join(box.data, 'freetvboxd.log')
  fill(tvheadend, 7 * KILOBYTE)
  fill(daemon, 3 * KILOBYTE)
  runCap(box)
  assert.equal(statSync(tvheadend).size, 7 * KILOBYTE * KILOBYTE)
  assert.equal(statSync(daemon).size, 0)
})

test('only one .1 generation is kept', () => {
  const box = sandbox()
  const exits = path.join(box.data, 'alpine/var/lib/minidlna/exits.log')
  fill(exits, 300)
  runCap(box)
  writeFileSync(exits, 'y'.repeat(300 * KILOBYTE))
  runCap(box)
  assert.equal(readFileSync(`${exits}.1`, 'utf8')[0], 'y')
})

test('missing logs are skipped', () => {
  assert.doesNotThrow(() => runCap(sandbox()))
})

test('the Bluetooth log is capped like the other small logs', () => {
  const box = sandbox()
  const bluetooth = path.join(box.data, 'freetvbox-bt.log')
  fill(bluetooth, 300)
  runCap(box)
  assert.equal(statSync(bluetooth).size, 0)
})

test('the update log on the stock rootfs is capped like the other small logs', () => {
  const box = sandbox()
  const update = path.join(box.home, 'update.log')
  fill(update, 300)
  runCap(box)
  assert.equal(statSync(update).size, 0)
  assert.equal(statSync(`${update}.1`).size, 300 * KILOBYTE)
})
