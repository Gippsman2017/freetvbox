import {awaySummary} from './away.js'
import {countText} from './format.js'

export const SETTINGS_INDEX = '#settings'

export const SETTINGS_GROUPS = [
  {key: 'system', label: 'System'},
  {key: 'channels', label: 'Channels'},
  {key: 'recordings', label: 'Recordings'},
  {key: 'picture-and-sound', label: 'Picture and sound'},
  {key: 'power-and-remote', label: 'Power and remote'},
  {key: 'network', label: 'Network'},
  {key: 'games', label: 'Games'},
  {key: 'kids-menu', label: 'Kids'},
]

export const SETTINGS_PAGES = [
  {key: 'about', label: 'About', group: 'system'},
  {key: 'status', label: 'Status', group: 'system'},
  {key: 'parental-controls', label: 'Parental controls', group: 'system'},
  {key: 'backup', label: 'Back up and restore', group: 'system'},
  {key: 'settings-lock', label: 'Settings lock', group: 'system'},
  {key: 'developer', label: 'Developer', group: 'system'},
  {key: 'ssh-access', label: 'SSH access', group: 'system', parent: 'developer'},
  {key: 'mcp-server', label: 'MCP server', group: 'system', parent: 'developer',
    subs: {connect: 'Connect the app'}},
  {key: 'http-api', label: 'HTTP API', group: 'system', parent: 'developer'},
  {key: 'restart-and-reset', label: 'Restart and reset', group: 'system'},
  {key: 'streams', label: 'Your streams', group: 'channels', subs: {add: 'Add a stream',
    playlist: 'Add from a playlist'}},
  {key: 'watch', label: 'Watch on another screen', group: 'recordings', view: 'watch'},
  {key: 'other-apps', label: 'Let other apps use recordings', group: 'recordings'},
  {key: 'plex-and-jellyfin', label: 'Let Plex and Jellyfin use the tuners', group: 'recordings'},
  {key: 'away-from-home', label: 'Away from home', group: 'network'},
  {key: 'this-device', label: 'This device', group: 'network'},
  {key: 'your-games', label: 'Your games', group: 'games', view: 'games'},
]

const PLAIN_VIEWS = ['remote', 'on-now', 'live-radio', 'guide', 'radio-guide', 'recordings',
  'scheduled', 'deleted', 'watch', 'games']
const RENAMED_VIEWS = {radio: 'live-radio'}
const OLD_STATUS_PAGES = {tuners: 'status', software: 'status', network: 'network'}
const RENAMED_PAGES = {'developer-access': 'ssh-access'}

const VIEW_TABS = {
  'on-now': ['on-now', 'remote'],
  'live-radio': ['on-now', 'remote'],
  'radio-guide': ['guide'],
  scheduled: ['recordings'],
  deleted: ['recordings'],
  watch: ['settings'],
  games: ['games', 'settings'],
}

export const routeOf = (hash) => {
  const address = String(hash ?? '').replace(/^#/, '')
  if (PLAIN_VIEWS.includes(address)) return {view: address}
  if (RENAMED_VIEWS[address]) return routeWithAddress(RENAMED_VIEWS[address])
  if (address === 'settings' || address.startsWith('settings/')) {
    return settingsRoute(address.slice('settings/'.length))
  }
  if (address === 'status' || address.startsWith('status/')) {
    return routeWithAddress(`settings/${oldStatusPage(address.slice('status/'.length))}`)
  }
  return {view: 'remote'}
}

export const addressOf = (route) => {
  if (route.view !== 'settings') return `#${route.view}`
  if (route.sub) return `${SETTINGS_INDEX}/${route.page.key}/${route.sub}`
  const key = route.page?.key ?? route.group?.key
  return key ? `${SETTINGS_INDEX}/${key}` : SETTINGS_INDEX
}

export const pageAddress = (page) => (page.view ? `#${page.view}` : `${SETTINGS_INDEX}/${page.key}`)

export const parentAddress = (route) => {
  if (route.sub) return `${SETTINGS_INDEX}/${route.page.key}`
  if (route.page) return `${SETTINGS_INDEX}/${route.page.parent ?? route.page.group}`
  return route.group ? SETTINGS_INDEX : null
}

export const parentLabel = (route) => {
  if (route.sub) return route.page.label
  if (!route.page) return 'Settings'
  const parent = SETTINGS_PAGES.find(({key}) => key === route.page.parent)
  return (parent ?? route.group).label
}

export const groupOf = (key) => SETTINGS_GROUPS.find((group) => group.key === key) ?? null

export const pagesIn = (groupKey) => SETTINGS_PAGES
  .filter(({group, parent}) => group === groupKey && !parent)

export const pagesUnder = (pageKey) => SETTINGS_PAGES.filter(({parent}) => parent === pageKey)

export const tabsOf = (view) => VIEW_TABS[view] ?? [view]

export const backActionOf = ({cameFrom, parent}) => cameFrom && cameFrom === parent
  ? 'history'
  : 'navigate'

export const hashOf = (url) => {
  const index = String(url).indexOf('#')
  return index === -1 ? '' : String(url).slice(index)
}

export const boxSummaries = ({freetvboxd, network, weakSignal}) => ({
  system: freetvboxd?.version ? `Version ${freetvboxd.version}` : 'No response',
  about: freetvboxd?.version || 'No response',
  status: weakSignal || tunerSummary(freetvboxd?.tuners),
  network: networkSummary(network),
  'away-from-home': awaySummary(freetvboxd?.tailnet),
  'ssh-access': onOff(freetvboxd?.developer?.enabled),
})

export const developerSummary = ({ssh, mcp}) => {
  if (ssh && mcp) return 'SSH and MCP on'
  if (ssh) return 'SSH on'
  return mcp ? 'MCP on' : 'Off'
}

export const onOff = (on) => on ? 'On' : 'Off'

const settingsRoute = (key) => {
  if (RENAMED_PAGES[key]) return routeWithAddress(`settings/${RENAMED_PAGES[key]}`)
  const group = groupOf(key)
  if (group) return {view: 'settings', group}
  const [pageKey, sub] = key.split('/')
  const parent = sub && SETTINGS_PAGES.find((candidate) => candidate.key === pageKey)
  if (parent?.subs) return {view: 'settings', page: parent, group: groupOf(parent.group), sub}
  const page = SETTINGS_PAGES.find((candidate) => candidate.key === key)
  if (page?.view) return routeWithAddress(page.view)
  if (page) return {view: 'settings', page, group: groupOf(page.group)}
  return key ? routeWithAddress('settings') : {view: 'settings'}
}

const routeWithAddress = (address) => {
  const route = routeOf(address)
  return {...route, address: addressOf(route)}
}

const oldStatusPage = (key) => OLD_STATUS_PAGES[key] ?? RENAMED_PAGES[key] ??
  (SETTINGS_PAGES.some((page) => page.key === key) ? key : 'status')

const tunerSummary = (tuners) => {
  if (!tuners) return 'No response'
  const busy = tuners.filter(({state}) => state !== 'idle').length
  return busy ? `${countText(busy, 'tuner')} in use` : 'All tuners free'
}

const networkSummary = (network) => {
  if (!network) return 'Offline'
  return {wifi: 'Wi-Fi', ethernet: 'Ethernet'}[network.kind] || 'Offline'
}
