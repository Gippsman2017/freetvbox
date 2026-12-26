export const HD_SERVICE_TYPES = [17, 25]
export const PLACE_NAMES = ['sydney', 'melbourne', 'brisbane', 'adelaide', 'perth', 'hobart',
  'darwin', 'canberra', 'newcastle', 'wollongong', 'gold coast', 'sunshine coast', 'regional']
export const GUIDE_MATCH_MINIMUM = 0.1
export const GUIDE_TIE_MARGIN = 0.01
export const GUIDE_MATCH_LEAD = 1.5

export const channelIndex = ({channels, services = [], dvb = []}) => {
  const serviceByUuid = new Map(services.map((service) => [service.uuid, service]))
  const serviceBySid = new Map()
  for (const service of services) {
    if (!serviceBySid.has(service.sid)) serviceBySid.set(service.sid, service)
  }
  const list = channels.filter((channel) => channel.enabled !== false).map((channel) => ({
    uuid: channel.uuid,
    name: channel.name || '',
    number: Number(channel.number) || 0,
    services: channel.services || [],
    hd: isHd({channel, serviceByUuid}),
  }))
  const sidByLcn = new Map(dvb.map((entry) => [entry.lcn, entry.sid]))
  return {channels: list, serviceBySid, sidByLcn}
}

export const matchChannel = (index, {lcn, name, preferHd = false}) => {
  const number = Number(lcn) || 0
  const service = index.serviceBySid.get(index.sidByLcn.get(number))
  const byService = number && channelOfService(index, service)
  const hdByName = preferHd && byService && wantsHdCopy({index, byService, name})
  if (hdByName) return hdByName
  if (byService) return {channel: byService, by: 'service', candidates: [byService]}
  const byNumber = number && index.channels.filter((channel) => channel.number === number)
  if (byNumber?.length === 1) return {channel: byNumber[0], by: 'number', candidates: byNumber}
  return matchByName(index, name)
}

const wantsHdCopy = ({index, byService, name}) => {
  if (byService.hd || !/hd\b/i.test(name || '')) return null
  const byName = matchByName(index, name)
  return byName?.channel.hd ? byName : null
}

export const matchByName = (index, name) => {
  const wanted = channelKey(name)
  if (!wanted) return null
  const candidates = preferredOrder(index.channels.filter((channel) =>
    channelKey(channel.name) === wanted))
  return candidates.length ? {channel: candidates[0], by: 'name', candidates} : null
}

export const channelKey = (name) => String(name || '').toLowerCase()
  .replace(/\+\s*1\b/g, ' plus1 ')
  .replace(new RegExp(`\\b(${PLACE_NAMES.join('|')})\\b`, 'g'), ' ')
  .replace(/^\s*channel\s+/, '')
  .replace(/[^a-z0-9]/g, '')

export const preferredOrder = (channels) => [...channels].sort((a, b) =>
  Number(b.hd) - Number(a.hd) ||
  Number(isTimeShifted(a)) - Number(isTimeShifted(b)) ||
  a.number - b.number)

export const guideMatch = ({fetchTitles, guideTitles, index}) => {
  if (!fetchTitles?.size) return null
  const scored = index.channels.map((channel) => ({channel,
    score: overlap(fetchTitles, guideTitles.get(channel.uuid))}))
  const best = Math.max(0, ...scored.map((entry) => entry.score))
  if (best < GUIDE_MATCH_MINIMUM) return null
  const isTied = (entry) => best - entry.score <= GUIDE_TIE_MARGIN
  const rival = Math.max(0, ...scored.filter((entry) => !isTied(entry)).map((entry) => entry.score))
  if (best < rival * GUIDE_MATCH_LEAD) return null
  const candidates = preferredOrder(scored.filter(isTied).map((entry) => entry.channel))
  return {channel: candidates[0], by: 'guide', candidates, score: Number(best.toFixed(2))}
}

export const guideTitlesOf = (events) => {
  const titles = new Map()
  for (const event of events) {
    if (!event.channelUuid || !event.title) continue
    if (!titles.has(event.channelUuid)) titles.set(event.channelUuid, new Set())
    titles.get(event.channelUuid).add(String(event.title).trim().toLowerCase())
  }
  return titles
}

export const uriPrefixesOf = (events) => {
  const counts = new Map()
  for (const event of events) {
    const uri = String(event.episodeUri || '')
    if (!event.channelUuid || !uri.startsWith('crid://')) continue
    const prefix = uri.slice(0, uri.lastIndexOf('/') + 1)
    const key = `${event.channelUuid}\t${prefix}`
    counts.set(key, (counts.get(key) || 0) + 1)
  }
  const prefixes = new Map()
  const ranked = [...counts.entries()].sort((a, b) => b[1] - a[1])
  for (const [key] of ranked) {
    const [channel, prefix] = key.split('\t')
    if (!prefixes.has(channel)) prefixes.set(channel, prefix)
  }
  return prefixes
}

export const uriOf = ({crid, channel, uriPrefixes}) => {
  const path = String(crid || '').trim().replace(/^\/+/, '')
  const prefix = channel && uriPrefixes.get(channel.uuid)
  return path && prefix ? `${prefix}${path}` : null
}

export const fetchGuideId = (fetchChannelId) => String(fetchChannelId || '').slice(2)

const channelOfService = (index, service) => {
  if (!service) return null
  const owners = new Set(service.channel || [])
  return index.channels.find((channel) => owners.has(channel.uuid) ||
    channel.services.includes(service.uuid)) || null
}

const isHd = ({channel, serviceByUuid}) =>
  (channel.services || []).some((uuid) =>
    HD_SERVICE_TYPES.includes(serviceByUuid.get(uuid)?.dvb_servicetype)) ||
  /hd\b/i.test(channel.name || '')

const isTimeShifted = (channel) => /\+\s*1\b/.test(channel.name)

const overlap = (a, b) => {
  if (!a?.size || !b?.size) return 0
  let shared = 0
  for (const title of a) if (b.has(title)) shared++
  return shared / (a.size + b.size - shared)
}
