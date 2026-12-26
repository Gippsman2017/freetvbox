import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, askToConfirm, copyText, toast} from './dom.js'
import {dayText, timeText} from './format.js'

export const NAME_LIMIT = 40
export const MCP_PAGE = '#settings/mcp-server'
export const CONNECT_PAGE = `${MCP_PAGE}/connect`

export const agentsStore = reactive({loaded: false, enabled: false, deleteAllowed: false,
  agents: [], problem: ''})

export const newKey = reactive({text: ''})

export const forgetNewKey = () => { newKey.text = '' }

export const forgetNewKeyAway = (route) => {
  if (route.page?.key !== 'mcp-server' || route.sub !== 'connect') forgetNewKey()
}

export const refreshAgents = async () => {
  try {
    const {enabled, delete_allowed: deleteAllowed, agents} = await api('GET', 'agents')
    Object.assign(agentsStore, {loaded: true, enabled, deleteAllowed, agents, problem: ''})
  } catch (error) {
    if (error.status === 401) throw error
    agentsStore.problem = error.message
  }
}

export const makeKey = async (typedName) => {
  const name = typedName.normalize('NFC').trim()
  const refusal = nameRefusal(name, agentsStore.agents)
  if (refusal) {
    toast(refusal)
    return false
  }
  try {
    const {key} = await api('POST', 'agents', {name})
    if (location.hash !== MCP_PAGE) return false
    newKey.text = key
    location.hash = CONNECT_PAGE
    return true
  } catch (error) {
    toast(error.message)
    await refreshAgents().catch(() => {})
    return false
  }
}

export const nameRefusal = (name, agents) => {
  if (!name) return 'Type a name first.'
  const taken = agents.some((agent) => agent.name.toLowerCase() === name.toLowerCase())
  return taken ? 'A key with this name exists. Choose another name.' : ''
}

export const confirmRemove = ({id, name}) => askToConfirm({
  title: `Remove ${name}?`,
  body: 'Its key stops working at once. To add it again, make a new key.',
  action: 'Remove',
  onConfirm: async () => {
    try {
      await api('DELETE', `agents/${id}`)
      agentsStore.agents = agentsStore.agents.filter((agent) => agent.id !== id)
      toast('Key removed')
    } finally {
      await refreshAgents().catch(() => {})
    }
  },
})

export const lastUsedText = (usedAt, clock, now = new Date()) => {
  if (!usedAt) return 'Never used'
  const day = dayText(usedAt, now).replace(/^(Today|Yesterday)$/, (word) => word.toLowerCase())
  return `Last used ${day}, ${timeText(usedAt, clock)}`
}

export const copyOrSelect = async ({text, field, copied, select}) => {
  if (await copyText(text)) return toast(copied)
  getSelection().selectAllChildren(field)
  toast(select)
}
