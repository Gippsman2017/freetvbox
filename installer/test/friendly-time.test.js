import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {friendlyTime, FRIENDLY_TIME} from '../src/friendly-time.js'
import {keptDate} from '../src/kept-settings.js'

const SUMMER = '20261224103826'
const WINTER = '20260624103826'

test('a kept set shows the local time of its UTC folder name', () => {
  const shown = (id) => ['Australia/Sydney', 'UTC', 'America/Los_Angeles']
    .map((timeZone) => keptDate({id, timeZone}))
  assert.deepEqual(shown(SUMMER), ['24 December 2026, 9:38 pm', '24 December 2026, 10:38 am',
    '24 December 2026, 2:38 am'])
  assert.deepEqual(shown(WINTER), ['24 June 2026, 8:38 pm', '24 June 2026, 10:38 am',
    '24 June 2026, 3:38 am'])
})

test('the day changes with the zone, and midnight and noon read 12', () => {
  const at = (iso, timeZone) => friendlyTime(new Date(iso), timeZone)
  assert.equal(at('2026-12-31T13:05:00Z', 'Australia/Sydney'), '1 January 2027, 12:05 am')
  assert.equal(at('2026-12-31T01:00:00Z', 'Australia/Sydney'), '31 December 2026, 12:00 pm')
  assert.equal(at('2027-01-01T02:00:00Z', 'America/Los_Angeles'), '31 December 2026, 6:00 pm')
})

test('the time in a kept settings file keeps its own offset', () => {
  const timeZone = 'Australia/Sydney'
  for (const kept of ['2026-12-24T10:38:26+0000', '2026-12-24T21:38:26+1100']) {
    assert.equal(keptDate({id: '1', kept, timeZone}), '24 December 2026, 9:38 pm')
  }
  assert.equal(keptDate({id: SUMMER, kept: 'junk', timeZone}), '24 December 2026, 9:38 pm')
  assert.equal(keptDate({id: '99999999999999'}), '99999999999999')
  assert.equal(keptDate({id: '12'}), '12')
})

test('with no zone given, the zone of the computer counts', () => {
  const source = new URL('../src/kept-settings.js', import.meta.url).href
  const inZone = (TZ) => execFileSync(process.execPath, ['--input-type=module', '-e',
    `import {keptDate} from '${source}'; process.stdout.write(keptDate({id: '${SUMMER}'}))`],
  {encoding: 'utf8', env: {...process.env, TZ}})
  assert.equal(inZone('Australia/Sydney'), '24 December 2026, 9:38 pm')
  assert.equal(inZone('America/Los_Angeles'), '24 December 2026, 2:38 am')
})

test('the installer window finds the time in a sentence', () => {
  const text = `Kept on ${keptDate({id: SUMMER, timeZone: 'UTC'})}. More.`
  assert.deepEqual(text.match(FRIENDLY_TIME), ['24 December 2026, 10:38 am'])
})
