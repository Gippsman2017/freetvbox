export const PLAYLIST_LIMIT = 100
export const PLAYLIST_BYTES = 1024 * 1024
const ADDRESS_LIMIT = 1024
const NAME_LIMIT = 63
const NAME_READ = 200

export const playlistOf = (text) => {
  const lines = String(text).slice(0, PLAYLIST_BYTES).replace(/^\ufeff/, '').split(/\r\n|\r|\n/)
  const found = lines.some((line) => /^\s*\[playlist\]\s*$/i.test(line))
    ? plsStreams(lines)
    : m3uStreams(lines)
  const byAddress = new Map()
  for (const stream of found) {
    const address = plainAddress(stream.address)
    if (!byAddress.has(address)) byAddress.set(address, stream)
  }
  const streams = [...byAddress.values()]
  return {streams: streams.slice(0, PLAYLIST_LIMIT), total: streams.length}
}

export const plainAddress = (address) => address.split('#')[0]
  .replace(/^[^:]+:\/\/[^/?]*/, (host) => host.toLowerCase())

export const isHlsText = (text) => String(text).includes('#EXT-X-')

export const nameFromAddress = (address) => {
  try {
    return new URL(address).hostname.replace(/^www\./, '')
  } catch {
    return ''
  }
}

const m3uStreams = (lines) => {
  const streams = []
  let details = null
  for (const line of lines.map((text) => text.trim())) {
    if (/^#EXTINF:/i.test(line)) details = extinfOf(line)
    if (!line || line.startsWith('#')) continue
    const stream = streamOf({address: line, ...details})
    if (stream) streams.push(stream)
    details = null
  }
  return streams
}

const extinfOf = (line) => {
  const attributes = Object.fromEntries([...line.matchAll(/([\w-]{1,40})="([^"]{0,400})"/g)]
    .map(([, name, value]) => [name.toLowerCase(), value]))
  const bare = line.replace(/"[^"]*"/g, (quoted) => ' '.repeat(quoted.length))
  const comma = bare.indexOf(',')
  const title = comma === -1 ? '' : line.slice(comma + 1)
  const radio = attributes.radio === 'true' || /\bradio\b/i.test(attributes['group-title'] ?? '')
  return {name: title.trim() || attributes['tvg-name'] || '', radio}
}

const plsStreams = (lines) => {
  const entries = new Map()
  for (const line of lines) {
    const [, field, number, value] = /^\s*(File|Title)(\d{1,5})\s*=\s*(.*)$/i.exec(line) ?? []
    if (!field) continue
    const entry = entries.get(number) ?? {}
    entries.set(number, {...entry, [field.toLowerCase()]: value.trim()})
  }
  return [...entries.values()]
    .map(({file, title}) => streamOf({address: file ?? '', name: title, radio: true}))
    .filter(Boolean)
}

const streamOf = ({address, name = '', radio = false}) => {
  if (!isWebAddress(address)) return null
  return {address, name: shortName(name) || nameFromAddress(address),
    radio: radio || looksLikeRadio(address)}
}

const isWebAddress = (address) => {
  if (address.length > ADDRESS_LIMIT || !/^https?:\/\/[^\s"<>\\^`{|}]+$/i.test(address)) return false
  return Boolean(nameFromAddress(address))
}

const looksLikeRadio = (address) => /\.(mp3|aac|ogg|opus)([?#]|$)/i.test(address)

const shortName = (name) => {
  const plain = name.replace(/[\p{Cc}\p{Cf}]+/gu, ' ').replace(/\s+/g, ' ').trim()
  let cut = [...plain.slice(0, NAME_READ)].slice(0, NAME_LIMIT).join('')
  while (new TextEncoder().encode(cut).length > NAME_LIMIT) cut = [...cut].slice(0, -1).join('')
  return cut.trim()
}
