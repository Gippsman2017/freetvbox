export const sizeText = (bytes) => {
  if (!(bytes > 0)) return ''
  if (bytes >= TERABYTE) return `${trimmed(bytes / TERABYTE)}TB`
  if (bytes >= GIGABYTE) return gigabytesText(bytes / GIGABYTE)
  return `${Math.max(1, Math.round(bytes / MEGABYTE))}MB`
}

export const wholeGigabytesText = (gigabytes) => `${gigabytes}GB`

export const durationText = (seconds) => {
  const minutes = Math.round(seconds / 60)
  if (minutes < 60) return shortMinutesText(minutes)
  const rest = minutes % 60
  const hours = `${Math.floor(minutes / 60)}h`
  return rest ? `${hours} ${shortMinutesText(rest)}` : hours
}

export const shortMinutesText = (minutes) => `${minutes} min`

export const megahertzText = (hertz) => `${(hertz / 1e6).toFixed(1)} MHz`

export const dayText = (epochSeconds, now = new Date()) => {
  const date = new Date(epochSeconds * 1000)
  const days = Math.round((startOfDay(now) - startOfDay(date)) / DAY)
  if (days === 0) return 'Today'
  if (days === 1) return 'Yesterday'
  const format = date.getFullYear() === now.getFullYear()
    ? DATE_FORMATS.shortDate
    : DATE_FORMATS.shortDateWithYear
  return format.format(date).replace(',', '')
}

export const FACT_SEPARATOR = '\u00a0· '

export const joinFacts = (facts) => facts.filter(Boolean).join(FACT_SEPARATOR)

export const factsIn = (text) => (text ? text.split(/[ \u00a0]· /) : [])

export const joinWholeFacts = (facts) => joinFacts(facts.filter(Boolean)
  .map((fact) => fact.replaceAll(' ', '\u00a0')))

export const namesText = (names) => {
  const unique = [...new Set(names)]
  const shown = unique.length > NAMES_SHOWN + 1 ? unique.slice(0, NAMES_SHOWN) : unique
  const rest = unique.length - shown.length
  const parts = rest ? [...shown, `${rest} more`] : shown
  return parts.length > 1
    ? `${parts.slice(0, -1).join(', ')} and ${parts.at(-1)}`
    : parts.join('')
}

export const deletedText = (epochSeconds, now = new Date()) => {
  if (!epochSeconds) return 'Deleted'
  const date = new Date(epochSeconds * 1000)
  const days = Math.round((startOfDay(now) - startOfDay(date)) / DAY)
  if (days <= 0) return 'Deleted today'
  if (days === 1) return 'Deleted yesterday'
  const format = days < 7 ? DATE_FORMATS.weekday : DATE_FORMATS.dayAndMonth
  return `Deleted ${format.format(date)}`
}

export const countText = (count, noun) => `${count} ${noun}${count === 1 ? '' : 's'}`

export const groupByShow = (recordings) => {
  const groups = new Map()
  for (const recording of recordings) {
    const title = recording.title || 'Untitled'
    if (!groups.has(title)) groups.set(title, {title, recordings: [], newest: 0, bytes: 0})
    const group = groups.get(title)
    group.recordings.push(recording)
    group.newest = Math.max(group.newest, recording.start)
    group.bytes += recording.size || 0
  }
  const byNewest = (a, b) => b.start - a.start
  return [...groups.values()]
    .map((group) => ({...group, recordings: [...group.recordings].sort(byNewest)}))
    .sort((a, b) => b.newest - a.newest)
}

export const episodeName = (recording) => recording.subtitle || recording.episode ||
  dayText(recording.start)

export const timeText = (epochSeconds, clock, compact = false) => {
  const date = new Date(epochSeconds * 1000)
  const minutes = String(date.getMinutes()).padStart(2, '0')
  if (clock === 24) return `${String(date.getHours()).padStart(2, '0')}:${minutes}`
  const meridiem = date.getHours() < 12 ? 'am' : 'pm'
  if (compact && date.getMinutes() === 0) return `${twelveHour(date)}${meridiem}`
  return `${twelveHour(date)}:${minutes}${meridiem}`
}

export const spanText = (start, stop, clock) => {
  const startDate = new Date(start * 1000)
  const sameHalf = (startDate.getHours() < 12) === (new Date(stop * 1000).getHours() < 12)
  const from = clock === 24 || !sameHalf
    ? timeText(start, clock)
    : `${twelveHour(startDate)}:${String(startDate.getMinutes()).padStart(2, '0')}`
  return `${from}–${timeText(stop, clock)}`
}

export const guideDayText = (epochSeconds, now = new Date(), longForm = false) => {
  const date = new Date(epochSeconds * 1000)
  const days = Math.round((startOfDay(date) - startOfDay(now)) / DAY)
  if (days === 0) return 'Today'
  if (days === -1) return 'Yesterday'
  if (days === 1) return 'Tomorrow'
  const format = longForm ? DATE_FORMATS.longDate : DATE_FORMATS.shortDay
  return format.format(date).replace(',', '')
}

export const nextAiringText = (epochSeconds, clock, now = new Date()) => {
  const date = new Date(epochSeconds * 1000)
  const days = Math.round((startOfDay(date) - startOfDay(now)) / DAY)
  const named = ['today', 'tomorrow'][days]
  const day = named || (days < 7 ? DATE_FORMATS.longWeekday : DATE_FORMATS.dayAndLongMonth).format(date)
  return `Record the next airing, ${day} ${timeText(epochSeconds, clock)}`
}

export const weekdayText = (epochSeconds) =>
  DATE_FORMATS.weekday.format(new Date(epochSeconds * 1000))

export const dateText = (epochSeconds, longForm) => {
  const format = longForm ? DATE_FORMATS.longDate : DATE_FORMATS.shortDate
  return format.format(new Date(epochSeconds * 1000)).replace(',', '')
}

export const dayStart = (date, days = 0) =>
  new Date(date.getFullYear(), date.getMonth(), date.getDate() + days)

export const tunerText = (tuner) => {
  if (tuner.state === 'idle') return 'Idle'
  const label = TUNER_STATES[tuner.state] || tuner.state
  return tuner.frequency ? `${label} · ${megahertzText(tuner.frequency)}` : label
}

const TUNER_STATES = {tuning: 'Tuning', streaming: 'In use', closing: 'Stopping',
  live: 'Watching live'}

const dateFormat = (options) => new Intl.DateTimeFormat('en-AU', options)

const DATE_FORMATS = {
  shortDate: dateFormat({weekday: 'short', day: 'numeric', month: 'short'}),
  shortDateWithYear: dateFormat({weekday: 'short', day: 'numeric', month: 'short',
    year: 'numeric'}),
  shortDay: dateFormat({weekday: 'short', day: 'numeric'}),
  longDate: dateFormat({weekday: 'long', day: 'numeric', month: 'long'}),
  weekday: dateFormat({weekday: 'short'}),
  longWeekday: dateFormat({weekday: 'long'}),
  dayAndLongMonth: dateFormat({day: 'numeric', month: 'long'}),
  dayAndMonth: dateFormat({day: 'numeric', month: 'short'}),
}

const NAMES_SHOWN = 3
const MEGABYTE = 1e6
const GIGABYTE = 1e9
const TERABYTE = 1e12
const DAY = 24 * 60 * 60 * 1000

const trimmed = (value) => (value >= 100 ? Math.round(value) : Number(value.toFixed(1))).toString()

const gigabytesText = (value) => `${value.toFixed(value >= 100 ? 0 : 1)}GB`

const twelveHour = (date) => date.getHours() % 12 || 12

const startOfDay = (date) => new Date(date.getFullYear(), date.getMonth(), date.getDate())

export const skippedNetworksText = (clash) => clash.networks
  .filter((network) => network.skipped).map((network) => network.name).join(' and ')

export const clashSizeText = (clash) =>
  `${clash.networks.length} networks, ${clash.tuners} tuners`

export const moveChoices = (index, count) => ({up: index > 0, down: index < count - 1})

export const START_EARLY_CHOICES = [0, 1, 2, 5, 10, 15]

export const FINISH_LATE_CHOICES = [0, 2, 5, 10, 15, 30, 60]

export const KEEP_CHOICES = [0, 3, 5, 10]

export const KEEP_DEFAULT = -1

export const minutesText = (minutes) => {
  if (minutes <= 0) return 'On time'
  return `${minutes} ${minutes === 1 ? 'minute' : 'minutes'}`
}

export const keepText = (keep) => (keep > 0 ? `Newest ${keep}` : 'All episodes')

export const choicesWith = (choices, value) => (choices.includes(value) || value < 0
  ? choices
  : [...choices, value].sort((a, b) => a - b))

export const paddingSummary = (startEarly, finishLate) => [
  startEarly > 0 && `−${shortMinutesText(startEarly)}`,
  finishLate > 0 && `+${shortMinutesText(finishLate)}`,
].filter(Boolean).join(', ')

export const CHANNEL_CHOICES = ['both', 'hd', 'sd']

export const channelsText = (channels) => ({hd: 'HD only', sd: 'SD only'})[channels] || 'Both'
