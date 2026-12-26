import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, toast} from './dom.js'
import {askForPin, waitText} from './pin-ask.js'
import {setSettingsSummary} from './settings.js'

export const RATING_LIMITS = [['none', 'No limit'], ['g', 'G and below'],
  ['pg', 'PG and below'], ['m', 'M and below'], ['ma15', 'MA15+ and below']]
export const UNRATED_CHOICES = [[false, 'Allowed'], [true, 'Need the PIN']]
export const PIN_TIMES = [['always', 'Always'], ['set_hours', 'Between set hours']]
export const UNLOCK_DURATIONS = [[0, 'Until the programme ends'], [15, '15 minutes'],
  [30, '30 minutes'], [60, '1 hour'], [120, '2 hours'], [180, '3 hours']]
export const GROUP_NOTE = 'Watching a blocked channel or a programme above the limit needs the PIN. ' +
  'This covers live TV and recordings. Sharing recordings with other devices is paused while ' +
  'parental controls are on.'
export const NO_LOCK_NOTE = 'Parental controls use the Settings PIN. You set one when you ' +
  'choose a limit or block a channel.'
export const LIMIT_NOTE = 'Children\'s programmes (C and P) count as G.'
export const UNRATED_NOTE = 'News, sport and some documentaries have no rating. Your own TV streams ' +
  'always need the PIN while parental controls are on.'
export const BLOCKED_NOTE = 'Blocked channels stay in Live TV and the Guide. Watching them needs the PIN.'
export const HOURS_NOTE = 'Outside the set hours, blocked channels and programmes play without the PIN.'
export const DURATION_NOTE = 'How long a programme or channel stays unlocked after the PIN.'
const MINUTE = 60
const HOUR_STEP_MINUTES = 15
const DAY_MINUTES = 24 * 60
const PAGE_ADDRESS = '#settings/parental-controls'
const NEEDS_NEW_PIN = 'Set a Settings PIN first'
const PIN_HELD_MS = 10 * 60 * 1000

export const parental = reactive({state: null, channels: [], unavailable: false, pin: null,
  pinUsedAt: 0, unlocked: false, busy: false})

export const loadParental = async () => {
  try {
    const [state, channels] = await Promise.all([api('GET', 'parental'), channelsOnPage()])
    Object.assign(parental, {state, channels, unavailable: false})
  } catch (error) {
    if (error.status === 401) throw error
    Object.assign(parental, {state: null, unavailable: true})
  }
  setSettingsSummary('parental-controls', parentalSummary(parental.state))
}

const channelsOnPage = async () => {
  if (location.hash !== PAGE_ADDRESS) return parental.channels
  const now = Math.floor(Date.now() / 1000)
  return (await api('GET', `guide?from=${now}&to=${now + MINUTE}`)).channels ?? []
}

export const holdPin = (pin) =>
  Object.assign(parental, {pin, pinUsedAt: Date.now(), unlocked: true})

export const heldPin = () => {
  if (Date.now() - parental.pinUsedAt >= PIN_HELD_MS) parental.pin = null
  if (parental.pin) parental.pinUsedAt = Date.now()
  return parental.pin
}

export const settingsPin = async (body) => {
  const held = heldPin()
  if (held) return held
  const pin = await askForPin({title: 'Type the Settings PIN', body})
  if (pin) holdPin(pin)
  return pin
}

export const dropPin = () => Object.assign(parental, {pin: null, unlocked: false})

export const parentalSummary = (state) => {
  if (!state) return ''
  if (!state.active) return 'Off'
  if (state.rating_limit !== 'none') return limitLabel(state.rating_limit)
  if (state.blocked_channels.length) return `${state.blocked_channels.length} blocked`
  return 'On'
}

export const limitLabel = (limit) => RATING_LIMITS.find(([key]) => key === limit)?.[1] ?? ''

export const hourChoices = ({clock, other}) => {
  const times = []
  for (let minutes = 0; minutes < DAY_MINUTES; minutes += HOUR_STEP_MINUTES) {
    const value = `${twoDigits(Math.floor(minutes / 60))}:${twoDigits(minutes % 60)}`
    if (value !== other) times.push([value, clockText(value, clock)])
  }
  return times
}

export const clockText = (time, clock) => {
  if (clock === 24) return time
  const [hour, minute] = time.split(':')
  return `${Number(hour) % 12 || 12}:${minute}${Number(hour) < 12 ? 'am' : 'pm'}`
}

const twoDigits = (number) => String(number).padStart(2, '0')

export const blockableChannels = (channels) => channels
  .filter(({hidden}) => !hidden)
  .sort((a, b) => a.number - b.number)

export const pinnedChanges = ({store, path, body, newPinBody}) => {
  const send = async (patch) => {
    if (store.state.lock_on && !await settingsPin(body)) return
    try {
      const pin = store.state.lock_on ? {pin: parental.pin} : {}
      store.state = await api('PATCH', path, {...patch, ...pin})
    } catch (error) {
      await recover({error, patch})
    }
  }
  const recover = async ({error, patch}) => {
    const wait = error.data?.wait_seconds ?? 0
    if (error.status === 429 || (error.status === 403 && wait > 0)) {
      parental.pin = null
      return toast(waitText(wait || MINUTE))
    }
    if (error.status === 403) {
      parental.pin = null
      store.state = {...store.state, lock_on: true}
      toast(error.message)
      return send(patch)
    }
    if (error.status === 409 && error.data?.error === NEEDS_NEW_PIN) return setPinThenSend(patch)
    toast(error.message)
  }
  const setPinThenSend = async (patch) => {
    const pin = await askForPin({title: 'Choose a Settings PIN', twice: true, body: newPinBody})
    if (!pin) return
    try {
      await api('PUT', 'settings-lock', {pin})
      store.state = {...store.state, lock_on: true}
      holdPin(pin)
      await send(patch)
    } catch (error) {
      toast(error.message)
    }
  }
  return async (patch) => {
    store.busy = true
    try {
      await send(patch)
    } finally {
      store.busy = false
    }
  }
}

const sendParental = pinnedChanges({store: parental, path: 'parental',
  body: 'Parental controls use the Settings PIN.',
  newPinBody: 'Parental controls use the Settings PIN. It also locks Settings.'})

export const changeParental = async (patch) => {
  try {
    await sendParental(patch)
  } finally {
    setSettingsSummary('parental-controls', parentalSummary(parental.state))
  }
}
