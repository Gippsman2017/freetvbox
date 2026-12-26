import {test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'
import {addressOf, developerSummary, pagesIn, pagesUnder, parentAddress, parentLabel, routeOf}
  from '../web/settings-routes.js'

const {lastUsedText, nameRefusal} = await import('../web/agents.js')
const {setupsFor} = await import('../web/agent-setups.js')

const KEY = `ftb_agent_${'7c1e'.repeat(16)}`
const setups = () => setupsFor({address: '192.168.1.51', key: KEY})
const codesOf = (wanted) => setups().find(({key}) => key === wanted).blocks
  .map(({code}) => code).filter(Boolean)

test('Developer is one row in System with three pages under it', () => {
  assert.ok(pagesIn('system').some(({label}) => label === 'Developer'))
  assert.ok(!pagesIn('system').some(({key}) => key === 'ssh-access'))
  assert.deepEqual(pagesUnder('developer').map(({key, label}) => [key, label]), [
    ['ssh-access', 'SSH access'], ['mcp-server', 'MCP server'], ['http-api', 'HTTP API']])
  const route = routeOf('#settings/http-api')
  assert.deepEqual([parentAddress(route), parentLabel(route)], ['#settings/developer', 'Developer'])
})

test('the page with the new key goes back to MCP server', () => {
  const route = routeOf('#settings/mcp-server/connect')
  assert.equal(addressOf(route), '#settings/mcp-server/connect')
  assert.deepEqual([parentAddress(route), parentLabel(route)],
    ['#settings/mcp-server', 'MCP server'])
})

test('the Developer row names what is on', () => {
  assert.equal(developerSummary({ssh: false, mcp: false}), 'Off')
  assert.equal(developerSummary({ssh: true, mcp: false}), 'SSH on')
  assert.equal(developerSummary({ssh: false, mcp: true}), 'MCP on')
  assert.equal(developerSummary({ssh: true, mcp: true}), 'SSH and MCP on')
})

test('the last use has a day and a time in the clock of the box', () => {
  const now = new Date(2026, 11, 23, 21, 0)
  const at = (...parts) => new Date(...parts).getTime() / 1000
  assert.equal(lastUsedText(0, 12, now), 'Never used')
  assert.equal(lastUsedText(at(2026, 11, 23, 19, 20), 12, now), 'Last used today, 7:20pm')
  assert.equal(lastUsedText(at(2026, 11, 22, 19, 20), 24, now), 'Last used yesterday, 19:20')
  assert.equal(lastUsedText(at(2026, 11, 9, 8, 5), 12, now), 'Last used Wed 9 Dec, 8:05am')
})

test('a name must be there and must not be taken', () => {
  assert.equal(nameRefusal('', []), 'Type a name first.')
  assert.match(nameRefusal('claude code', [{name: 'Claude Code'}]), /exists/)
  assert.equal(nameRefusal('Laptop', [{name: 'Claude Code'}]), '')
})

test('the Claude Code command is one line with the address and the key', () => {
  assert.deepEqual(codesOf('claude-code'), ['claude mcp add --scope user --transport http ' +
    `freetvbox http://192.168.1.51/mcp --header "Authorization: Bearer ${KEY}"`])
})

test('the Claude Desktop settings start the tested bridge', () => {
  const [code] = codesOf('claude-desktop')
  assert.deepEqual(JSON.parse(code).mcpServers.freetvbox, {command: 'npx',
    args: ['-y', 'mcp-remote@0.19.0', 'http://192.168.1.51/mcp', '--header',
      'Authorization:${AUTH_HEADER}', '--allow-http', '--no-oauth'],
    env: {AUTH_HEADER: `Bearer ${KEY}`}})
})

test('the other apps get each value and the JSON, and no placeholder stays', () => {
  const [address, name, value, code] = codesOf('other-apps')
  assert.deepEqual([address, name, value],
    ['http://192.168.1.51/mcp', 'Authorization', `Bearer ${KEY}`])
  assert.deepEqual(JSON.parse(code).mcpServers.freetvbox, {type: 'http', url: address,
    headers: {Authorization: value}})
  assert.doesNotMatch(JSON.stringify(setups()), /\{(address|key)\}/)
})
