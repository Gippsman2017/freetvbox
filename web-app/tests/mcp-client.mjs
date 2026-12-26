import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import {officialProblems} from './mcp-schema.mjs'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

export const MODERN = '2026-07-28'
export const LEGACY = '2025-11-25'
export const META = {'io.modelcontextprotocol/protocolVersion': MODERN,
  'io.modelcontextprotocol/clientCapabilities': {},
  'io.modelcontextprotocol/clientInfo': {name: 'Test', version: '1'}}

const KEYS_ON_THE_BOX = 14

export const startMcp = async ({env = {}, webEnv = {}} = {}) => {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-mcp-'))
  const binary = await buildWebApp()
  const mock = await startMock({env: {MOCK_AGENTS: 'on', ...env}})
  const data = path.join(work, 'data')
  const token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({env: webEnv, args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(mock.tvheadendPort),
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  const stop = () => {
    for (const {child} of [web, mock]) child.kill()
    fs.rmSync(work, {recursive: true, force: true})
  }
  const log = []
  web.child.stdout.on('data', (chunk) => log.push(String(chunk)))
  const client = clientFor({port: web.port, mock})
  return {...client, token, stop, log: () => log.join(''), web, work}
}

const clientFor = ({port, mock}) => {
  const base = `http://127.0.0.1:${port}`
  const box = `http://127.0.0.1:${mock.freetvboxdPort}`
  const recorder = `http://127.0.0.1:${mock.tvheadendPort}`
  const keys = []
  let key = ''
  let nextId = 0

  const json = async (url, body) => (await fetch(url,
    body === undefined ? {} : {method: 'POST', body: JSON.stringify(body)})).json()

  const newKey = async (name = `Agent ${++nextId}`) => {
    if (keys.length === KEYS_ON_THE_BOX) {
      await fetch(`${box}/agents/${keys.shift().id}`, {method: 'DELETE'})
    }
    const made = await json(`${box}/agents`, {name})
    keys.push(made)
    key = made.key
    return made
  }

  const post = async ({body, headers = {}, method = 'POST', target = '/mcp', without = []}) => {
    if (!key) await newKey()
    const all = {'Authorization': `Bearer ${key}`, 'Content-Type': 'application/json',
      'Accept': 'application/json, text/event-stream', ...headers}
    for (const name of without) delete all[name]
    const response = await fetch(`${base}${target}`, {method, headers: all,
      body: method === 'GET' ? undefined : typeof body === 'string' ? body : JSON.stringify(body)})
    const text = await response.text()
    const answer = text ? JSON.parse(text) : null
    checkEnvelope(answer)
    return {status: response.status, headers: response.headers, text, answer,
      result: answer?.result, error: answer?.error}
  }

  const modern = (method, params = {}, options = {}) => {
    const named = params.name ?? params.uri
    return post({...options, body: {jsonrpc: '2.0', id: options.id ?? ++nextId, method,
      params: {...params, _meta: options.meta ?? META}},
    headers: {'MCP-Protocol-Version': MODERN, 'Mcp-Method': method,
      ...(named && {'Mcp-Name': named}), ...options.headers}})
  }

  const legacy = (method, params, options = {}) => post({...options,
    headers: {'MCP-Protocol-Version': LEGACY, ...options.headers},
    body: {jsonrpc: '2.0', id: options.id ?? ++nextId, method, ...(params && {params})}})

  const call = async (name, args = {}) => {
    const {status, result, text} = await modern('tools/call', {name, arguments: args})
    assert.equal(status, 200, text)
    assert.deepEqual(officialProblems(MODERN, 'CallToolResult', result), [], text)
    const data = JSON.parse(result.content[0].text)
    assert.ok(result.content[0].text.length <= 20 * 1024, `${name} is too long`)
    if (!result.isError) assert.match(data.box_time.local, /T\d\d:\d\d:\d\d[+-]\d\d:\d\d$/)
    return {...data, failed: result.isError, picture: result.content[1]}
  }

  const answer = (server, fixed) => json(`${server}/mock/answer`, fixed)

  return {base, box, recorder, port, newKey, post, modern, legacy, call, json,
    fixBox: (fixed) => answer(box, fixed), fixRecorder: (fixed) => answer(recorder, fixed),
    setTv: (state) => json(`${box}/mock/agent/tv`, state),
    setAgents: (query) => json(`${box}/mock/agents?${query}`),
    seen: () => json(`${box}/mock/seen`),
    calls: async () => (await json(`${box}/mock/control`)).calls,
    raw: (text) => raw(port, text), key: () => key}
}

const checkEnvelope = (answer) => {
  if (!answer) return
  const name = answer.error ? 'JSONRPCErrorResponse' : 'JSONRPCResultResponse'
  const revision = answer.result?.resultType || answer.error ? MODERN : LEGACY
  assert.deepEqual(officialProblems(revision, name, answer), [])
}

export const raw = (port, text) => new Promise((resolve, reject) => {
  const socket = net.connect(port, '127.0.0.1')
  const chunks = []
  socket.on('data', (chunk) => chunks.push(chunk))
  socket.on('error', reject)
  socket.on('close', () => {
    const all = Buffer.concat(chunks).toString()
    const [head, ...body] = all.split('\r\n\r\n')
    resolve({status: Number(head.split(' ')[1]), head, body: body.join('\r\n\r\n')})
  })
  socket.write(text)
})
