import {test} from 'node:test'
import assert from 'node:assert/strict'
import {seriesPlan, anchoredTitle} from '../src/fetch-series.js'
import {context, seriesTag} from './fetch-fixtures.js'

test('maps a Fetch series link to a title and channel rule with margins', () => {
  const [entry] = seriesPlan({seriesTags: [seriesTag()], rules: [], context: context()})
  assert.equal(entry.action, 'create')
  assert.deepEqual(entry.conf, {
    enabled: true, name: 'Example Show', title: '^Example Show( ?[-:(].*)?$', fulltext: false,
    channel: 'c-ten-hd', start: 'Any', start_window: 'Any', weekdays: [1, 2, 3, 4, 5, 6, 7],
    start_extra: 2, stop_extra: 10, pri: 2, record: 14, config_name: 'config-default',
    comment: 'freetvbox fetch-import 0011111100333333 rank 1',
  })
  assert.equal('serieslink' in entry.conf, false)
})

test('keeps a limit on episodes and rounds part minutes up', () => {
  const [entry] = seriesPlan({seriesTags: [seriesTag({episodesToKeep: 5, leadTime: 30000,
    lagTime: 0})], rules: [], context: context()})
  assert.equal(entry.conf.maxcount, 5)
  assert.equal(entry.conf.start_extra, 1)
  assert.equal(entry.conf.stop_extra, 0)
})

test('skips rules TVHeadend already has and rules with no channel', () => {
  const rules = [{name: 'example show', channel: 'c-ten-hd'}]
  const plan = seriesPlan({seriesTags: [seriesTag(),
    seriesTag({name: 'Lost', channelName: 'Nowhere', channelNumber: 400})], rules,
  context: context()})
  assert.deepEqual(plan.map((entry) => [entry.action, entry.reason]),
    [['skip', 'exists'], ['skip', 'no-channel']])
})

test('escapes regular expression characters in the title', () => {
  assert.equal(anchoredTitle("I'm a Celebrity... (Live)?"),
    "^I'm a Celebrity\\.\\.\\. \\(Live\\)\\?( ?[-:(].*)?$")
})

test('carries the Fetch rank so the box can order recording priority', () => {
  const [ranked] = seriesPlan({seriesTags: [seriesTag({priority: 7})], rules: [],
    context: context()})
  assert.match(ranked.conf.comment, / rank 7$/)
  const [unranked] = seriesPlan({seriesTags: [seriesTag({priority: undefined})], rules: [],
    context: context()})
  assert.equal(unranked.conf.comment, 'freetvbox fetch-import 0011111100333333')
})
