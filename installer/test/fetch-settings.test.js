import {test} from 'node:test'
import assert from 'node:assert/strict'
import {settingsPlan, mergedSettings, timezoneOf, wantedSettings} from '../src/fetch-settings.js'

test('adds Fetch subtitles only where Freetvbox has no value yet', () => {
  const sources = {userEnv: {subtitles: true}, localSettings: {AUTO_RESOLUTION: true}, output: {}}
  const fresh = settingsPlan({sources})
  assert.deepEqual(fresh, [{key: 'subtitles', value: 1, action: 'add', current: null}])
  assert.equal(mergedSettings({current: 'clock=24', plan: fresh}), 'clock=24\nsubtitles=1\n')
  const chosen = settingsPlan({sources, current: 'subtitles=0\n'})
  assert.equal(chosen[0].action, 'keep')
  assert.equal(mergedSettings({current: 'subtitles=0\n', plan: chosen}), null)
})

test('reads subtitles from the caption language when the stock file has none', () => {
  assert.deepEqual(wantedSettings({localSettings: {CAPTIONS: {language: 'English'}}}),
    {subtitles: 1})
  assert.deepEqual(wantedSettings({localSettings: {CAPTIONS: {language: 'Off'}}}),
    {subtitles: 0})
  assert.deepEqual(wantedSettings({}), {})
})

test('copies a fixed Fetch resolution and leaves automatic to Freetvbox', () => {
  assert.deepEqual(wantedSettings({localSettings: {AUTO_RESOLUTION: false},
    output: {video_hd_tvsystem: '7'}}), {resolution: 2})
  assert.deepEqual(wantedSettings({localSettings: {AUTO_RESOLUTION: false},
    output: {video_hd_tvsystem: '99'}}), {})
  assert.deepEqual(wantedSettings({localSettings: {AUTO_RESOLUTION: true},
    output: {video_hd_tvsystem: '5'}}), {})
})

test('maps the Fetch time zone offsets to a zone name in summer and winter', () => {
  assert.equal(timezoneOf({time_zone: '600', time_zone_change: '660'}), 'Australia/Sydney')
  assert.equal(timezoneOf({time_zone: '660', time_zone_change: '600'}), 'Australia/Sydney')
  assert.equal(timezoneOf({time_zone: '630', time_zone_change: '570'}), 'Australia/Adelaide')
  assert.equal(timezoneOf({time_zone: '600'}), 'Australia/Brisbane')
  assert.equal(timezoneOf({time_zone: '480', time_zone_change: '480'}), 'Australia/Perth')
  assert.equal(timezoneOf({time_zone: '0'}), null)
  assert.equal(timezoneOf({}), null)
})
