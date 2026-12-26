export const PIN_LENGTH = 6
export const PAIRING_MIN_MS = 2000
export const SETTINGS_PIN_MIN_MS = 1000
export const TICK_DRAWN_MS = 500
export const PAIRED_READ_MS = 1500
export const BLANK_PIN_ENTRY = {digits: '', failed: false, checking: false}

export const pinDigits = (text) => String(text ?? '').replace(/\D/g, '').slice(0, PIN_LENGTH)

export const pinAfterTyping = (entry, text) => ({...entry, digits: pinDigits(text), failed: false})

export const shouldCheckPin = ({digits, checking}) => digits.length === PIN_LENGTH && !checking

export const pinChecking = (digits) => ({...BLANK_PIN_ENTRY, digits, checking: true})

export const pinAfterFailure = ({digits}, status) =>
  ({...BLANK_PIN_ENTRY, digits: canRetryPin(status) ? digits : '', failed: true})

export const canRetryPin = (status) => status === 0 || status >= 500

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

export const pinAnswer = async ({request, minimumMs, introDone, wait = pause}) => {
  request.catch(() => {})
  await introDone
  await wait(minimumMs)
  return request
}

export const pairedHold = (wait = pause) => wait(TICK_DRAWN_MS + PAIRED_READ_MS)
