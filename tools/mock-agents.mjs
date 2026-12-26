import {randomBytes} from 'node:crypto'

const LIMIT = 16
const NAME_LIMIT = 40
const DAY = 86400

export const createAgents = ({readBody, sendStatus}) => {
  const state = {enabled: process.env.MOCK_AGENTS === 'on', delete_allowed: false, failing: false,
    clock_set: true}
  let agents = []

  const keys = new Map()

  const makeAgent = ({name, used_at: usedAt = 0}) => {
    const agent = {id: randomBytes(8).toString('hex'), name,
      added_at: Math.floor(Date.now() / 1000), used_at: usedAt}
    agents = [...agents, agent]
    return agent
  }

  const todayAt = (hours, minutes, days = 0) =>
    Math.floor(new Date().setHours(hours, minutes, 0, 0) / 1000) - days * DAY

  const change = (params) => {
    for (const name of ['enabled', 'delete_allowed', 'failing', 'clock_set']) {
      if (params.has(name)) state[name] = params.get(name) === '1'
    }
    if (params.has('count')) {
      agents = []
      const names = ['Claude Code', 'Claude Desktop']
      for (let index = 0; index < Number(params.get('count')); index++) {
        makeAgent({name: names[index] ?? `App ${index + 1}`,
          used_at: index ? 0 : todayAt(19, 20)})
      }
    }
    return {...state, agents}
  }

  const refuse = (response, status, code, error) => sendStatus(response, status, {error, code})

  const add = async (request, response) => {
    const name = String(JSON.parse(await readBody(request) || '{}').name ?? '').trim()
    if (!state.enabled) return refuse(response, 409, 'agents_off', 'Turn it on on the TV first')
    if (!name || name.length > NAME_LIMIT || /freetvbox/i.test(name)) {
      return refuse(response, 400, 'bad_input', 'Choose another name')
    }
    if (agents.length >= LIMIT) {
      return refuse(response, 409, 'agents_full', 'This box has 16 keys. Remove one first')
    }
    const {id} = makeAgent({name})
    const key = `ftb_agent_${randomBytes(32).toString('hex')}`
    keys.set(key, id)
    return sendStatus(response, 200, {id, name, key})
  }

  const check = async (request, response) => {
    const {key} = JSON.parse(await readBody(request) || '{}')
    if (!state.enabled) return refuse(response, 409, 'agents_off', 'The MCP server is off')
    const agent = agents.find(({id}) => id === keys.get(key))
    if (!agent) return refuse(response, 401, 'wrong_key', 'Wrong key')
    agent.used_at = Math.floor(Date.now() / 1000)
    return sendStatus(response, 200, {id: agent.id, name: agent.name,
      delete_allowed: state.delete_allowed, clock_set: state.clock_set})
  }

  const remove = (response, id) => {
    if (!agents.some((agent) => agent.id === id)) {
      return refuse(response, 404, 'no_agent', 'No key with that id')
    }
    agents = agents.filter((agent) => agent.id !== id)
    return sendStatus(response, 200, {removed: id})
  }

  const hasAgent = (wanted) => agents.some(({id}) => id === wanted)

  const route = async (request, response, url) => {
    if (url.pathname === '/mock/agents') return sendStatus(response, 200, change(url.searchParams))
    if (state.failing) return refuse(response, 503, 'box_busy', 'The box is busy. Try again')
    const id = url.pathname.slice('/agents/'.length)
    if (request.method === 'POST' && id === 'check') return check(request, response)
    if (request.method === 'DELETE' && id) return remove(response, id)
    if (url.pathname !== '/agents') return refuse(response, 404, 'no_agent', 'No key with that id')
    if (request.method === 'POST') return add(request, response)
    if (request.method !== 'GET') return sendStatus(response, 405, {error: 'Use GET or POST'})
    return sendStatus(response, 200, {enabled: state.enabled,
      delete_allowed: state.delete_allowed, agents, limit: LIMIT})
  }

  return {route, hasAgent}
}
