import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {$, api, toast} from './dom.js'
import {clashSizeText, durationText, joinFacts, wholeGigabytesText} from './format.js'
import {DONE, optionsSheet, refreshAfterChange} from './guide.js'

export const NAME_LIMIT = 60
const DAY_MINUTES = 24 * 60
const FIRST_LENGTH_MINUTES = 60
const START_STEP_MINUTES = 30
const CHECK_WAIT_MS = 150
const NEW_RECORDING = 'new'

export const STATE_TEXT = {
  started: 'The start time has passed. Recording starts now.',
  passed: 'This time has passed. Choose a later time.',
  too_long: 'Choose an end time within 12 hours of the start time.',
  no_clock: 'The box clock is not set. Check the internet connection of the box, then try again.',
}

export const byTime = reactive({channels: [], days: [], clock: 12, form: null, check: null,
  saving: false})

let checkTimer = 0
let checksSent = 0

export const openRecordByTime = async () => {
  const box = await api('GET', 'scheduled/by-time')
  const today = box.clock_set ? box.today : phoneDay(new Date())
  Object.assign(byTime, {channels: box.channels, days: dayChoices(today, box.days),
    clock: box.clock, check: null, saving: false,
    form: firstForm({channels: box.channels, today, time: box.time})})
  Object.assign(optionsSheet, {kind: 'by-time', recording: null, rule: null, saving: false})
  $('series-options').showModal()
  await checkNow()
}

export const firstForm = ({channels, today, time}) => {
  const next = (Math.floor(minutesOf(time) / START_STEP_MINUTES) + 1) * START_STEP_MINUTES
  return {channel: channels[0]?.uuid ?? '', day: next < DAY_MINUTES ? today : dayAfter(today),
    start: timeOf(next), end: timeOf(next + FIRST_LENGTH_MINUTES), name: null}
}

export const changeForm = (changes) => {
  Object.assign(byTime.form, changes)
  clearTimeout(checkTimer)
  checkTimer = setTimeout(checkNow, CHECK_WAIT_MS)
}

export const chooseStart = (start) => {
  const {start: before, end} = byTime.form
  changeForm({start, end: timeOf(minutesOf(end) + minutesOf(start) - minutesOf(before))})
}

export const record = async () => {
  byTime.saving = true
  try {
    clearTimeout(checkTimer)
    const {name} = await api('POST', 'scheduled/by-time',
      {...requestOf(byTime.form), skips: skipsOf(byTime.check).map(({uuid}) => uuid)})
    $('series-options').close()
    toast(DONE.record(name))
    await refreshAfterChange()
  } catch (error) {
    toast(error.message)
    if (optionsSheet.kind === 'by-time' && $('series-options').open) await checkNow()
  } finally {
    byTime.saving = false
  }
}

const checkNow = async () => {
  clearTimeout(checkTimer)
  const number = ++checksSent
  try {
    const check = await api('POST', 'scheduled/by-time/check', requestOf(byTime.form))
    if (number === checksSent) byTime.check = check
  } catch (error) {
    if (number !== checksSent) return
    byTime.check = null
    toast(error.message)
  }
}

const requestOf = ({channel, day, start, end, name}) => ({channel, day, start, end,
  name: name ?? ''})

export const canRecord = (check) => Boolean(check?.ready)

export const lengthText = ({minutes, next_day: nextDay, end_day: endDay}) =>
  joinFacts([durationText(minutes * 60), nextDay && `Ends ${shortDay(endDay)}`])

export const guideText = ({guide}) => {
  if (!guide) return ''
  if (!guide.count) return 'Nothing in the Guide for this time'
  const more = guide.count - 1
  return `In the Guide: ${guide.title}${more ? ` and ${more} more` : ''}`
}

export const diskText = ({disk}) => {
  if (!disk) return ''
  const needed = wholeGigabytesText(disk.needed_gb)
  const free = wholeGigabytesText(disk.free_gb)
  return `Uses about ${needed}. ${disk.fits ? '' : 'Only '}${free} free.`
}

export const clashText = (check) => {
  const skips = skipsOf(check)
  if (!skips.length) return ''
  const {networks, tuners} = check.clash
  const names = skipsByNetwork(skips).map(([network, titles]) =>
    `${listText(titles)} on ${network}`)
  return `Clash: ${clashSizeText({networks: {length: networks}, tuners})}. ` +
    `${listText(names)} will be skipped.`
}

export const recordLabel = (check) => {
  const others = skipsOf(check).filter(({uuid}) => uuid !== NEW_RECORDING)
  if (!others.length) return 'Record'
  return `Record and skip ${listText(skipsByNetwork(others).map(([network]) => network))}`
}

const skipsOf = (check) => check?.clash?.skips ?? []

const skipsByNetwork = (skips) => {
  const networks = new Map()
  for (const {network, title} of skips) {
    networks.set(network, [...(networks.get(network) ?? []), title])
  }
  return [...networks]
}

const listText = (names) => (names.length > 1
  ? `${names.slice(0, -1).join(', ')} and ${names.at(-1)}`
  : names.join(''))

export const dayChoices = (today, count) => {
  const names = ['Today, ', 'Tomorrow, ']
  return Array.from({length: count}, (_, index) => index).reduce(({day, choices}, index) => ({
    day: dayAfter(day), choices: [...choices, [day, `${names[index] ?? ''}${shortDay(day)}`]],
  }), {day: today, choices: []}).choices
}

const SHORT_DAY = new Intl.DateTimeFormat('en-AU', {weekday: 'short', day: 'numeric',
  month: 'short', timeZone: 'UTC'})

const shortDay = (day) => SHORT_DAY.format(new Date(`${day}T00:00:00Z`)).replace(',', '')

const dayAfter = (day) => {
  const date = new Date(`${day}T00:00:00Z`)
  date.setUTCDate(date.getUTCDate() + 1)
  return date.toISOString().slice(0, 10)
}

const phoneDay = (date) => [date.getFullYear(), date.getMonth() + 1, date.getDate()]
  .map((part) => String(part).padStart(2, '0')).join('-')

const minutesOf = (time) => {
  const [hours, minutes] = time.split(':').map(Number)
  return hours * 60 + minutes
}

const timeOf = (minutes) => {
  const inDay = ((minutes % DAY_MINUTES) + DAY_MINUTES) % DAY_MINUTES
  return [Math.floor(inDay / 60), inDay % 60]
    .map((part) => String(part).padStart(2, '0')).join(':')
}
