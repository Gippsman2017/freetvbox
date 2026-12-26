import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {startMcp} from './mcp-client.mjs'

const PING = {jsonrpc: '2.0', id: 1, method: 'ping'}
const SETTING = /Settings › System › Developer › MCP server/
let mcp

before(async () => { mcp = await startMcp() })
after(() => mcp?.stop())

const api = async (method, route, {body, key = mcp.token} = {}) => {
  const response = await fetch(`${mcp.base}/api/v1/${route}`, {method, body: JSON.stringify(body),
    headers: {Authorization: `Bearer ${key}`, 'Content-Type': 'application/json'}})
  return {status: response.status, answer: await response.json()}
}

test('a paired device lists, adds and removes keys, and a new key works at once', async () => {
  const added = await api('POST', 'agents', {body: {name: 'Claude Code', other: 1}})
  assert.equal(added.status, 200)
  assert.match(added.answer.key, /^ftb_agent_[0-9a-f]{64}$/)
  const headers = {Authorization: `Bearer ${added.answer.key}`}
  assert.equal((await mcp.post({body: PING, headers})).status, 200)
  const {answer} = await api('GET', 'agents')
  assert.ok(answer.agents.find(({name}) => name === 'Claude Code').used_at > 0)
  assert.doesNotMatch(JSON.stringify(answer), /ftb_agent_/)
  const taken = await api('POST', 'agents', {body: {name: 'claude CODE'}})
  assert.deepEqual([taken.status, taken.answer.code], [409, 'name_taken'])
  assert.equal((await api('POST', 'agents', {body: {name: 7}})).status, 400)
  assert.equal((await api('POST', 'agents', {body: {name: 'My Freetvbox'}})).status, 400)
  for (const id of ['', 'x', '..%2fsettings', `${added.answer.id}0`, 'a'.repeat(16)]) {
    assert.equal((await api('DELETE', `agents/${id}`)).status, 404, id)
  }
  assert.equal((await api('DELETE', `agents/${added.answer.id}`)).status, 200)
  assert.equal((await mcp.post({body: PING, headers})).status, 401)
})

test('an agent key opens nothing but /mcp', async () => {
  const {key} = await mcp.newKey()
  const uuid = 'a'.repeat(32)
  for (const [method, route] of [['GET', 'status'], ['DELETE', `recordings/${uuid}`],
    ['GET', 'agents'], ['POST', 'agents'], ['GET', 'media'], ['PATCH', 'parental']]) {
    const body = method === 'GET' ? undefined : {}
    assert.equal((await api(method, route, {key, body})).status, 401, route)
  }
  for (const target of ['/media/playlist.m3u', `/media/recordings/${uuid}.ts`]) {
    const response = await fetch(`${mcp.base}${target}`,
      {headers: {Authorization: `Bearer ${key}`}})
    assert.equal(response.status, 401, target)
  }
  const noHeader = await fetch(`${mcp.base}/api/v1/agents`, {method: 'POST', body: '{"name":"x"}',
    headers: {Cookie: `ftb_token=${mcp.token}`}})
  assert.equal(noHeader.status, 403)
})

test('33: only wrong keys count and wait, and a good key from the same address goes on', async (context) => {
  const limited = await startMcp()
  context.after(limited.stop)
  for (let count = 0; count < 15; count++) {
    assert.equal((await limited.post({body: PING, without: ['Authorization']})).status, 401)
  }
  assert.equal((await limited.post({body: PING})).status, 200)
  const statuses = []
  for (let index = 0; index < 11; index++) {
    const Authorization = `Bearer ftb_agent_${String(index).padStart(64, '0')}`
    statuses.push((await limited.post({body: PING, headers: {Authorization}})).status)
  }
  assert.deepEqual(statuses, [...Array(10).fill(401), 429])
  assert.equal((await limited.post({body: PING})).status, 200)
  assert.equal((await limited.post({body: PING, without: ['Authorization']})).status, 401)
  const blocked = await limited.post({body: PING, headers: {Authorization: 'Bearer old'}})
  assert.equal(blocked.status, 429)
  const wait = Number(blocked.headers.get('retry-after'))
  assert.ok(wait > 0 && wait <= 60)
  assert.doesNotMatch(limited.log(), /ftb_agent_/)
})

test('47: off gives 404 with the setting, before every other check', async (context) => {
  const off = await startMcp()
  context.after(off.stop)
  await off.newKey()
  await off.setAgents('enabled=0')
  const body = JSON.stringify({...PING, params: {x: 'a'.repeat(100 * 1024)}})
  for (const options of [{body: PING}, {body}, {body: PING, method: 'GET'},
    {body: PING, without: ['Authorization']}, {body: PING, headers: {Origin: 'http://evil.com'}}]) {
    const {status, error} = await off.post(options)
    assert.equal(status, 404)
    assert.match(error.message, SETTING)
  }
  const refused = await fetch(`${off.base}/api/v1/agents`, {method: 'POST', body: '{"name":"New"}',
    headers: {Authorization: `Bearer ${off.token}`}})
  assert.deepEqual([refused.status, (await refused.json()).code], [409, 'agents_off'])
  await off.setAgents('enabled=1')
  const until = Date.now() + 3000
  while ((await off.post({body: PING})).status !== 200) assert.ok(Date.now() < until)
  await off.setAgents('failing=1')
  const failing = await off.post({body: PING})
  assert.deepEqual([failing.status, failing.headers.get('retry-after')], [503, '5'])
})

test('a crowd without a key asks the box once a second at most', async (context) => {
  const quiet = await startMcp()
  context.after(quiet.stop)
  const asked = async (route) => (await quiet.seen())
    .filter((line) => line === `freetvboxd GET ${route}`).length
  const before = {agents: await asked('/agents'), status: await asked('/status')}
  const started = Date.now()
  const crowd = (host) => Promise.all(Array.from({length: 10}, () => quiet.raw(
    `POST /mcp HTTP/1.1\r\nHost: ${host}\r\nContent-Length: 2\r\n\r\n{}`)))
  for (let round = 0; round < 3; round++) {
    assert.ok((await crowd('evil.example.com')).every(({status}) => status === 403))
    assert.ok((await crowd('127.0.0.1')).every(({status}) => status === 401))
  }
  const most = Math.ceil((Date.now() - started) / 1000) + 1
  assert.ok(await asked('/agents') - before.agents <= most)
  assert.ok(await asked('/status') - before.status <= most)
})
