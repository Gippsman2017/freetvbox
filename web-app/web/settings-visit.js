import {$, api, onSettingsLocked} from './dom.js'
import {dropPin, holdPin, parental} from './parental.js'
import {LOCK_LIMIT_MS, askForPin, endVisit} from './pin-ask.js'

export const SETTINGS_BODY = 'Settings are locked with a PIN.'
const PAIR_BODY = 'The PIN lets you pair another device.'
const DELETE_BODY = 'The PIN lets you delete recordings for good.'
const SETTINGS_VIEWS = ['settings', 'watch', 'games']

const visit = {area: null, asking: null}

export const wireSettingsVisit = () => {
  onSettingsLocked((path) => {
    parental.unlocked = false
    return askOnce(bodyFor(path))
  })
  window.addEventListener('pagehide', () => lockAgain({keepalive: true}))
}

export const openSettings = async ({ready} = {}) => {
  enterView('settings')
  const {on, unlocked} = await readLock()
  if (!on || unlocked !== false) {
    parental.unlocked = Boolean(on)
    return true
  }
  await ready
  if (visit.area !== 'settings') return false
  return askOnce(SETTINGS_BODY)
}

export const enterView = (view) => {
  const area = areaOf(view)
  if (area === visit.area) return
  visit.area = area
  lockAgain()
}

export const areaOf = (view) => SETTINGS_VIEWS.includes(view) ? 'settings' : view

export const bodyFor = (path) => {
  if (path === 'pair/invite') return PAIR_BODY
  return path.startsWith('recordings/') ? DELETE_BODY : SETTINGS_BODY
}

export const cancelPin = () => {
  if ($('pin-ask').open) $('pin-ask').close('cancel')
}

const readLock = () => api('GET', 'settings-lock', undefined, LOCK_LIMIT_MS).catch((error) => {
  if (error.status === 401) throw error
  return {on: false}
})

const askOnce = (body) => {
  visit.asking ??= unlock(body).finally(() => { visit.asking = null })
  return visit.asking
}

const unlock = async (body) => {
  const pin = await askForPin({title: 'Type the Settings PIN', body})
  if (pin) holdPin(pin)
  return Boolean(pin)
}

const lockAgain = (options) => {
  const {unlocked} = parental
  dropPin()
  endVisit({relock: unlocked, ...options})
}
