import {test} from 'node:test'
import assert from 'node:assert/strict'
import {REPORT_LIMIT, inCodeBlock, reportText} from '../src/report-text.js'

const GITHUB_LIMIT = 65536
const partsOf = JSON.parse
const lines = (count) => Array.from({length: count}, (_, index) => `line ${index} ${'x'.repeat(90)}`)

test('a report that fits is kept whole, with no code block', () => {
  const report = {host: '192.168.1.50', log: lines(200).join('\n'), list: lines(20)}
  const text = reportText({report})
  assert.match(text, /^\{/)
  assert.deepEqual(partsOf(text), report)
})

test('a long report loses the middle of its long logs and still fits in a GitHub post', () => {
  const report = {host: '192.168.1.50', short: lines(4), frequencies: [{frequency: 1}, {frequency: 2}],
    details: Object.fromEntries(['a', 'b', 'c', 'd', 'e'].map((name) => [name, lines(300)])),
    log: lines(300).join('\n')}
  const text = reportText({report})
  assert.ok(inCodeBlock(text).length <= REPORT_LIMIT && REPORT_LIMIT < GITHUB_LIMIT)
  const parts = partsOf(text)
  assert.deepEqual([parts.host, parts.short, parts.frequencies], [report.host, report.short, report.frequencies])
  assert.equal(parts.details.a[0], report.details.a[0])
  assert.equal(parts.details.a.at(-1), report.details.a.at(-1))
  assert.match(parts.details.a.join('\n'), /… 2\d\d lines were cut here …/)
  assert.match(parts.log, /^line 0 [^]*lines were cut here[^]*line 299 x+$/)
})

test('a report that is cut at the limit keeps the end of its code block', () => {
  const report = Object.fromEntries(Array.from({length: 900}, (_, index) => [`part ${index}`, 'x'.repeat(200)]))
  const pasted = inCodeBlock(reportText({report}))
  assert.equal(pasted.length, REPORT_LIMIT)
  assert.match(pasted, /^```json\n\{[^]*x\n```\n$/)
})
