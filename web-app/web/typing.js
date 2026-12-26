import {$, api} from './dom.js'

const POLL_MS = 1000
const ENTER_HINTS = {search: 'search', password: 'go', text: 'done'}

const state = {field: null, polling: false, timer: 0, sending: false, waiting: null,
  revealed: false, edited: false}

export const wireTyping = () => {
  $('type-box').addEventListener('submit', (event) => {
    event.preventDefault()
    sendText(true)
  })
  $('type-text').addEventListener('input', () => {
    state.edited = true
    sendText(false)
  })
  $('type-reveal').addEventListener('click', toggleReveal)
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden && state.polling) poll()
  })
}

export const startTyping = () => {
  if (state.polling) return
  state.polling = true
  poll()
}

export const stopTyping = () => {
  state.polling = false
  clearTimeout(state.timer)
  showField(null)
}

const poll = async () => {
  clearTimeout(state.timer)
  if (!state.polling) return
  if (!document.hidden) {
    try {
      const field = await api('GET', 'text')
      if (state.polling) showField(field.active ? field : null)
    } catch {
      showField(null)
    }
  }
  if (state.polling) state.timer = setTimeout(poll, POLL_MS)
}

const showField = (field) => {
  const box = $('type-box')
  const input = $('type-text')
  const fresh = field?.id !== state.field?.id
  state.field = field
  box.hidden = !field
  if (!field) {
    input.value = ''
    return
  }
  if (fresh) startField(field)
  const typing = document.activeElement === input || state.sending || state.waiting
  if (!typing && field.kind !== 'password' && input.value !== field.text) input.value = field.text
}

const startField = (field) => {
  const input = $('type-text')
  const secret = field.kind === 'password'
  state.revealed = false
  state.edited = false
  $('type-label').textContent = field.label
  $('type-done').textContent = field.done || 'Done'
  $('type-reveal').hidden = !secret
  $('type-reveal').setAttribute('aria-pressed', 'false')
  $('type-reveal').textContent = 'Show'
  $('type-note').textContent = secret && field.length
    ? 'What you type here replaces the password on the TV.'
    : 'What you type here appears on the TV.'
  input.type = secret ? 'password' : field.kind === 'search' ? 'search' : 'text'
  input.maxLength = field.max
  input.enterKeyHint = ENTER_HINTS[field.kind] || 'done'
  input.value = secret ? '' : field.text
}

const toggleReveal = () => {
  state.revealed = !state.revealed
  $('type-text').type = state.revealed ? 'text' : 'password'
  $('type-reveal').setAttribute('aria-pressed', String(state.revealed))
  $('type-reveal').textContent = state.revealed ? 'Hide' : 'Show'
  $('type-text').focus()
}

const sendText = async (submit) => {
  if (!state.field) return
  const typed = state.edited ? {text: $('type-text').value} : {}
  state.waiting = {id: state.field.id, ...typed, submit: submit || Boolean(state.waiting?.submit)}
  if (state.sending) return
  state.sending = true
  while (state.waiting) {
    const next = state.waiting
    state.waiting = null
    try {
      await api('POST', 'text', next)
    } catch (error) {
      if (error.status === 409) showField(null)
    }
  }
  state.sending = false
  if (submit) $('type-text').blur()
}
