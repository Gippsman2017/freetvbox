import {$, api, toast} from './dom.js'
import {qrModules} from './qr.js'

const SVG = 'http://www.w3.org/2000/svg'
const TICK_MS = 1000
const EXPIRED_TEXT = 'This code expired. Choose Done, then Pair another device for a new code.'

const countdown = {timer: null}

export const wireInvite = () => {
  $('invite').addEventListener('click', openInvite)
  $('invite-sheet').addEventListener('close', stopCountdown)
}

export const expiryText = (secondsLeft) => {
  if (secondsLeft <= 0) return EXPIRED_TEXT
  const minutes = Math.floor(secondsLeft / 60)
  const seconds = String(secondsLeft % 60).padStart(2, '0')
  return `This code expires in ${minutes}:${seconds}.`
}

export const addressOf = (link) => (link ? new URL(link).origin : location.origin)

const openInvite = async () => {
  const button = $('invite')
  if (button.disabled || $('invite-sheet').open) return
  button.disabled = true
  try {
    showInvite(await api('POST', 'pair/invite'))
  } catch (error) {
    toast(error.message)
  } finally {
    button.disabled = false
  }
}

const showInvite = ({code, expires_in: expiresIn, link}) => {
  $('invite-scan').hidden = !link
  $('invite-qr').hidden = !link
  $('invite-qr').replaceChildren(...(link ? [qrSvg(link)] : []))
  $('invite-address').textContent = addressOf(link)
  $('invite-code').textContent = code
  startCountdown(Date.now() + expiresIn * 1000)
  $('invite-sheet').showModal()
}

const startCountdown = (endsAt) => {
  stopCountdown()
  const tick = () => {
    const secondsLeft = Math.max(0, Math.ceil((endsAt - Date.now()) / 1000))
    $('invite-expiry').textContent = expiryText(secondsLeft)
    $('invite-code').classList.toggle('expired', secondsLeft === 0)
    if (!secondsLeft) stopCountdown()
  }
  tick()
  countdown.timer = setInterval(tick, TICK_MS)
}

const stopCountdown = () => {
  clearInterval(countdown.timer)
  countdown.timer = null
}

export const qrSvg = (link, label = 'QR code of the pairing link') => {
  const modules = qrModules(link)
  const svg = document.createElementNS(SVG, 'svg')
  svg.setAttribute('viewBox', `0 0 ${modules.length} ${modules.length}`)
  svg.setAttribute('role', 'img')
  svg.setAttribute('aria-label', label)
  const dark = document.createElementNS(SVG, 'path')
  dark.setAttribute('d', darkModulePath(modules))
  svg.append(dark)
  return svg
}

const darkModulePath = (modules) => modules
  .flatMap((row, y) => row.flatMap((isDark, x) => (isDark ? [`M${x} ${y}h1v1h-1z`] : [])))
  .join('')
