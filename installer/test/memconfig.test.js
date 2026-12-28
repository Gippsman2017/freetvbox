import {test} from 'node:test'
import assert from 'node:assert/strict'
import {
  installedMemconfig, hookProbeMemconfig, stripOurTokens, hasOurTokens, fallbackAddressOf,
  validateOriginal,
} from '../src/memconfig.js'

const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'

test('installed value appends runlevel and hook to the stock value, with no kernel ip setting', () => {
  assert.equal(installedMemconfig({original: STOCK}),
    `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`)
})

test('installing over an existing install does not duplicate tokens', () => {
  const once = installedMemconfig({original: STOCK})
  assert.equal(installedMemconfig({original: once}), once)
})

test('upgrading an install that still has the kernel ip setting drops it', () => {
  const older = `${STOCK} ip=169.254.1.254::0.0.0.0:255.255.0.0::eth0:off runlevel=9 ` +
    'LD_PRELOAD=/root/freetvbox/hook.so'
  assert.equal(installedMemconfig({original: older}), installedMemconfig({original: STOCK}))
})

test('the dev-era value strips back to stock', () => {
  const dev = `${STOCK} ip=10.0.0.89::10.0.0.88:255.0.0.0::eth0:off runlevel=9 ` +
    'LD_PRELOAD=/root/freetvbox/hook.so'
  assert.equal(stripOurTokens(dev), STOCK)
  assert.equal(hasOurTokens(dev), true)
  assert.equal(hasOurTokens(STOCK), false)
})

test('hook probe adds only the preload', () => {
  assert.equal(hookProbeMemconfig({original: STOCK}), `${STOCK} LD_PRELOAD=/root/freetvbox/hook.so`)
})

test('fallback address stays inside usable link-local hosts', () => {
  assert.equal(fallbackAddressOf('00:11:22:33:00:ff'), '169.254.1.254')
  assert.throws(() => fallbackAddressOf('nonsense'))
})

test('unusual MEMCONFIG values are refused', () => {
  assert.equal(validateOriginal(STOCK), null)
  assert.match(validateOriginal(''), /no memory setting \(MEMCONFIG\)/)
  assert.match(validateOriginal('quiet'), /unusual/)
  assert.match(validateOriginal(`${STOCK} x='y'`), /quote/)
})
