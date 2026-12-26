import {test} from 'node:test'
import assert from 'node:assert/strict'
import {redactSecrets} from '../src/redact.js'
import {enableFeatureMarkers} from '../src/install.js'

test('masks Wi-Fi keys written as name=value', () => {
  assert.equal(redactSecrets('ssid=Home\npsk=hunter2\npasswd=abc def'),
    'ssid=Home\npsk=********\npasswd=******** def')
})

test('masks keys passed to the wl tool', () => {
  assert.equal(redactSecrets('wl -i wlan0 set_pmk "my secret"'), 'wl -i wlan0 set_pmk ********')
})

test('masks nested report values and keeps other fields', () => {
  assert.deepEqual(redactSecrets({host: '1.2.3.4', logs: ['psk=x'], count: 3}),
    {host: '1.2.3.4', logs: ['psk=********'], count: 3})
})

test('feature markers clear a stale Wi-Fi attempt and turn Wi-Fi on', () => {
  const command = enableFeatureMarkers({dataDir: '/tmp/sda1/freetvbox'})
  assert.match(command, /touch \/tmp\/sda1\/freetvbox\/display\.enabled/)
  assert.match(command, /\/tmp\/sda1\/freetvbox\/freetvbox-web\.enabled/)
  assert.match(command, /rm -f \/tmp\/sda1\/freetvbox\/wifi\.attempt; touch \/tmp\/sda1\/freetvbox\/wifi\.enabled/)
})
