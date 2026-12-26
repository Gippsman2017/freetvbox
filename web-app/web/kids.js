import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, toast} from './dom.js'
import {clockText, parental, pinnedChanges, settingsPin} from './parental.js'
import {waitText} from './pin-ask.js'
import {setSettingsSummary} from './settings.js'

export const KIDS_LEAD = 'A menu with only what you choose here. With the lock on, leaving it needs ' +
  'the PIN.'
export const LOCK_NOTE = 'Leaving the kids menu then needs the Settings PIN. Share with other ' +
  'devices pauses while the lock is on.'
export const LOCK_PLAIN_ON_NOTE = 'Leaving the kids menu then needs the Settings PIN. The full ' +
  'menu then stays until someone opens Kids again. Share with other ' +
  'devices pauses while the lock is on.'
export const POWER_ON_NOTE = 'Also after standby and after a power cut.'
export const LIMIT_NOTE = 'A programme above this stays locked, also on a chosen channel.'
export const EXIT_BUTTONS = [['menu_3', 'Menu 3 times'], ['menu_text', 'Menu, Text, Menu, Text'],
  ['menu_text_info', 'Menu, Text, Info, Menu, Text, Info'], ['arrows', 'Arrows only']]
export const BUTTONS_NOTE = 'Press them on the kids screen, then type the PIN. On any remote you can also ' +
  'press Up, Up, Down, Down, Left, Right, Left, Right.'
export const BEDTIME_NOTE = 'A message shows on the TV 10 minutes and 1 minute before.'
export const BEDTIME_PLAIN_ON_NOTE = `${BEDTIME_NOTE} Bedtime works while Kids is open. For each ` +
  'night, turn on “Open Kids when the box turns on”.'
const STEP_MINUTES = 15
const HOUR = 60
const BEDTIME_FIRST = 16 * HOUR
const BEDTIME_LAST = 23 * HOUR + 45
const MORNING_FIRST = 4 * HOUR
const MORNING_LAST = 11 * HOUR + 45

export const kids = reactive({state: null, unavailable: false, busy: false})

export const loadKids = async () => {
  try {
    Object.assign(kids, {state: await api('GET', 'kids-menu'), unavailable: false})
  } catch (error) {
    if (error.status === 401) throw error
    Object.assign(kids, {state: null, unavailable: true})
  }
  showSummary()
}

export const kidsOffered = (state) => Boolean(state?.available)

export const kidsSummary = (state) => {
  if (!kidsOffered(state)) return null
  if (state.opens === 'off') return 'Off'
  return state.locked_now ? 'On, locked' : 'On'
}

export const introOf = (settings) => settings && 'kids_intro' in settings
  ? {plays: settings.kids_intro, music: settings.kids_intro_music}
  : null

export const chosenText = (list) => list?.length ? `${list.length} chosen` : 'None chosen'

export const bedtimeChoices = (clock) => timesBetween({first: BEDTIME_FIRST, last: BEDTIME_LAST, clock})

export const morningChoices = (clock) => timesBetween({first: MORNING_FIRST, last: MORNING_LAST, clock})

export const changeKids = async (patch) => {
  try {
    await sendKids(patch)
  } finally {
    showSummary()
  }
}

export const openFullMenu = async () => {
  kids.busy = true
  try {
    const pin = await settingsPin('The PIN opens the full menu on the TV.')
    if (!pin) return
    kids.state = await api('POST', 'kids-menu/leave', {pin})
    toast('The full menu is open on the TV')
  } catch (error) {
    parental.pin = null
    const wait = error.data?.wait_seconds ?? 0
    toast(wait > 0 ? waitText(wait) : error.message)
  } finally {
    kids.busy = false
  }
}

const showSummary = () => setSettingsSummary('kids-menu', kidsSummary(kids.state))

const sendKids = pinnedChanges({store: kids, path: 'kids-menu',
  body: 'The kids menu uses the Settings PIN.',
  newPinBody: 'The kids menu uses the Settings PIN. It also locks Settings.'})

const timesBetween = ({first, last, clock}) => {
  const times = []
  for (let minutes = first; minutes <= last; minutes += STEP_MINUTES) {
    const value = `${twoDigits(Math.floor(minutes / HOUR))}:${twoDigits(minutes % HOUR)}`
    times.push([value, clockText(value, clock)])
  }
  return times
}

const twoDigits = (number) => String(number).padStart(2, '0')
