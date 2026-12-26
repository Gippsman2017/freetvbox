import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {startMcp} from './mcp-client.mjs'

const CALLS = [['whats_on', {}], ['search_guide', {text: 'harbour'}], ['list_bookings', {}],
  ['list_recordings', {limit: 50}], ['tv_state', {picture: true}],
  ['box_status', {include: ['summary', 'signal', 'settings']}], ['play_on_tv', {channel: 'ABC'}],
  ['change_settings', {brightness: 1}], ['record_programme', {title: 'Zebra Crossing'}],
  ['list_own_media', {place: 'usb-1'}]]
const WARM_ROUNDS = 40
const ROUNDS = Number(process.env.MCP_MEMORY_ROUNDS || 60)
const GROWTH_KILOBYTES = 3000
const MEASUREMENTS = 3

const sanitized = /fsanitize/.test(process.env.WEB_APP_CFLAGS)

test('memory does not grow with the number of calls', {skip: sanitized}, async (context) => {
  const mcp = await startMcp({env: {MOCK_LIBRARY: 'full'}})
  context.after(mcp.stop)
  const memory = () => Number(execFileSync('ps', ['-o', 'rss=', '-p', mcp.web.child.pid]))
  const run = async (rounds) => {
    for (let round = 0; round < rounds; round++) {
      if (round % 5 === 0) await mcp.newKey()
      for (const [name, input] of CALLS) await mcp.call(name, input)
      await mcp.post({body: '{', without: ['Authorization']})
      await mcp.post({body: '['.repeat(500)})
    }
  }
  const idle = memory()
  await run(WARM_ROUNDS)
  const measured = [memory()]
  const grew = () => measured.at(-1) - measured.at(-2) >= GROWTH_KILOBYTES
  do {
    await run(ROUNDS)
    measured.push(memory())
  } while (grew() && measured.length <= MEASUREMENTS)
  context.diagnostic(`idle ${idle} KB, then ${measured.join(', ')} KB`)
  assert.ok(!grew(), `${measured.join(' KB, then ')} KB`)
})
