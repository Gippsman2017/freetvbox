import {$, api, startNewVisit, timeoutSignal} from './dom.js'
import {countText} from './format.js'
import {SETTINGS_PIN_MIN_MS, pinAnswer} from './pin-entry.js'

const MINUTE = 60
const NO_SUCH_ROUTE = 404
export const LOCK_LIMIT_MS = 3000

export const waitText = (seconds) => {
  const minutes = Math.ceil(seconds / MINUTE)
  return seconds > MINUTE
    ? `Too many wrong PINs. Try again in ${countText(minutes, 'minute')}.`
    : `Too many wrong PINs. Try again in ${countText(Math.max(1, seconds), 'second')}.`
}

export const askForPin = (question) =>
  new Promise((resolve) => showPinQuestion(question, resolve))

export const checkPin = (pin) => {
  const request = api('POST', 'settings-lock/unlock', {pin}).catch((error) => {
    if (error.status !== NO_SUCH_ROUTE) throw error
  })
  return pinAnswer({request, minimumMs: SETTINGS_PIN_MIN_MS})
}

export const endVisit = ({relock = true, keepalive = false} = {}) => {
  const headers = startNewVisit()
  if (relock) sendRelock({headers, keepalive})
}

export const pinRefusal = ({status, data, message}) => {
  const wait = data?.wait_seconds ?? 0
  return status === 429 || wait > 0 ? waitText(wait || MINUTE) : message
}

export const pinAskProblem = ({pin, again, twice}) => {
  if (!/^[0-9]{4}$/.test(pin)) return 'Type 4 digits.'
  if (twice && pin !== again) return 'The PINs do not match.'
  return ''
}

export const showPinWait = ({fields, mark, waiting}) => {
  for (const field of fields) field.readOnly = waiting
  mark.hidden = !waiting
}

const sendRelock = ({headers, keepalive}) => fetch('/api/v1/settings-lock/relock', {
  method: 'POST', keepalive, credentials: 'same-origin', headers,
  signal: timeoutSignal(LOCK_LIMIT_MS),
}).catch(() => {})

const showPinQuestion = ({title, body, twice = false}, resolve) => {
  const dialog = $('pin-ask')
  const form = $('pin-ask-form')
  const field = $('pin-ask-pin')
  const listeners = new AbortController()
  const check = {abort: null, answerLost: false}
  $('pin-ask-title').textContent = title
  $('pin-ask-body').textContent = body
  form.reset()
  $('pin-ask-again-field').hidden = !twice
  $('pin-ask-again').required = twice
  $('pin-ask-ok').hidden = !twice
  $('pin-ask-forgot').hidden = twice
  $('pin-ask-problem').textContent = ''
  const showWait = (waiting) =>
    showPinWait({fields: [field], mark: $('pin-ask-wait'), waiting})
  const start = async () => {
    const abort = new AbortController()
    check.abort = abort
    $('pin-ask-problem').textContent = ''
    showWait(true)
    try {
      await checkPin(field.value)
      if (abort.signal.aborted) return
      check.abort = null
      dialog.close('ok')
    } catch (error) {
      if (abort.signal.aborted) return
      check.abort = null
      if (!error.status) check.answerLost = true
      showWait(false)
      field.value = ''
      $('pin-ask-problem').textContent = pinRefusal(error)
      field.focus()
    }
  }
  const type = () => {
    if (twice || check.abort) return
    if (/^[0-9]{4}$/.test(field.value)) start()
    else if (field.value) $('pin-ask-problem').textContent = ''
  }
  const ignoreKeys = (event) => {
    if (check.abort && !['Escape', 'Tab'].includes(event.key)) event.preventDefault()
  }
  const submit = (event) => {
    if (event.submitter === $('pin-ask-cancel')) return
    const problem = pinAskProblem({pin: field.value, again: $('pin-ask-again').value, twice})
    if (twice && !problem) return
    event.preventDefault()
    if (!check.abort) $('pin-ask-problem').textContent = problem
  }
  const close = () => {
    listeners.abort()
    check.abort?.abort()
    if (dialog.returnValue !== 'ok' && (check.abort || check.answerLost)) endVisit()
    showWait(false)
    resolve(dialog.returnValue === 'ok' ? field.value : null)
  }
  const {signal} = listeners
  field.addEventListener('input', type, {signal})
  field.addEventListener('keydown', ignoreKeys, {signal})
  form.addEventListener('submit', submit, {signal})
  dialog.addEventListener('close', close, {signal})
  dialog.returnValue = ''
  $('pin-ask-cancel').onclick = () => dialog.close('cancel')
  dialog.showModal()
  field.focus()
}
