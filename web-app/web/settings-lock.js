import {$, api, toast} from './dom.js'
import {setSettingsSummary} from './settings.js'
import {onOff} from './settings-routes.js'
import {dropPin, holdPin, loadParental} from './parental.js'
import {checkPin, pinRefusal, showPinWait} from './pin-ask.js'

const lock = {on: false, checking: null}

export const wireSettingsLock = () => {
  $('settings-lock-new').addEventListener('click', () => openForm(lock.on ? 'change' : 'first'))
  $('settings-lock-off').addEventListener('click', () => openForm('off'))
  $('settings-lock-cancel').addEventListener('click', closeForm)
  $('settings-lock-form').addEventListener('submit', submitForm)
}

export const renderSettingsLock = async () => {
  try {
    showLock(await api('GET', 'settings-lock'))
  } catch (error) {
    $('settings-lock-state').textContent = error.message
  }
}

const showLock = ({on}) => {
  lock.on = on
  setSettingsSummary('settings-lock', onOff(on))
  $('settings-lock-state').textContent = lockStateText(on)
  $('settings-lock-new').textContent = on ? 'Change the PIN' : 'Turn the lock on'
  showLockButtons($('settings-lock-form').hidden)
}

export const lockStateText = (on) => on
  ? 'On. Opening Settings on the TV or in the web app needs a 4-digit PIN. To change the PIN ' +
    'or turn the lock off, type the current PIN.'
  : 'Off. Turn the lock on to stop children changing settings.'

export const FORM_MODES = {
  first: {old: false, fresh: true, save: 'Save PIN', note: ''},
  change: {old: true, fresh: true, save: 'Save PIN', note: ''},
  off: {old: true, fresh: false, save: 'Turn the lock off', note: 'Parental controls turn off ' +
    'too, until you set a new PIN. Anyone with the remote or a paired phone can then change ' +
    'settings.'},
}

const openForm = (mode) => {
  const form = $('settings-lock-form')
  const {old, fresh, save, note} = FORM_MODES[mode]
  form.reset()
  form.dataset.mode = mode
  form.hidden = false
  showLockButtons(false)
  showFields($('settings-lock-old-field'), old)
  showFields($('settings-lock-new-fields'), fresh)
  $('settings-lock-form-note').textContent = note
  $('settings-lock-form-note').hidden = !note
  $('settings-lock-save').textContent = save
  $('settings-lock-save').classList.toggle('danger', mode === 'off')
  $('settings-lock-save').classList.toggle('primary', mode !== 'off')
  $(old ? 'settings-lock-old' : 'settings-lock-pin').focus()
}

const showFields = (group, shown) => {
  group.hidden = !shown
  for (const input of group.querySelectorAll('input')) input.disabled = !shown
}

const closeForm = () => {
  lock.checking?.abort()
  lock.checking = null
  showWait(false)
  const form = $('settings-lock-form')
  form.reset()
  form.hidden = true
  showLockButtons(true)
}

const showLockButtons = (shown) => {
  $('settings-lock-new').hidden = !shown
  $('settings-lock-off').hidden = !shown || !lock.on
}

export const pinProblem = (pin, again) => {
  if (!/^[0-9]{4}$/.test(pin)) return 'Type 4 digits.'
  if (pin !== again) return 'The PINs do not match.'
  return ''
}

export const formProblem = ({mode, oldPin, pin, again}) => {
  if (FORM_MODES[mode].old && !/^[0-9]{4}$/.test(oldPin)) return 'Type the current PIN.'
  return FORM_MODES[mode].fresh ? pinProblem(pin, again) : ''
}

export const lockRequest = ({mode, oldPin, pin}) => {
  const old = FORM_MODES[mode].old ? {old_pin: oldPin} : {}
  return mode === 'off'
    ? {method: 'DELETE', body: old}
    : {method: 'PUT', body: {pin, ...old}}
}

const showWait = (waiting) => {
  showPinWait({fields: $('settings-lock-form').querySelectorAll('.pin'),
    mark: $('settings-lock-wait'), waiting})
  $('settings-lock-save').disabled = waiting
}

const submitForm = async (event) => {
  event.preventDefault()
  if (lock.checking) return
  const mode = $('settings-lock-form').dataset.mode
  const typed = {mode, oldPin: $('settings-lock-old').value, pin: $('settings-lock-pin').value,
    again: $('settings-lock-again').value}
  const problem = formProblem(typed)
  if (problem) return toast(problem)
  const {method, body} = lockRequest(typed)
  const checking = new AbortController()
  lock.checking = checking
  showWait(true)
  try {
    if (FORM_MODES[mode].old) {
      await checkPin(typed.oldPin)
    }
    if (checking.signal.aborted) return
    showLock(await api(method, 'settings-lock', body))
    lock.checking = null
    closeForm()
    if (mode === 'off') dropPin()
    else holdPin(typed.pin)
    toast(mode === 'off'
      ? 'Settings lock turned off'
      : 'PIN saved. Opening Settings now needs it.')
    await loadParental()
  } catch (error) {
    if (checking.signal.aborted) return
    lock.checking = null
    showWait(false)
    $('settings-lock-old').value = ''
    $(FORM_MODES[mode].old ? 'settings-lock-old' : 'settings-lock-pin').focus()
    toast(pinRefusal(error))
  }
}
