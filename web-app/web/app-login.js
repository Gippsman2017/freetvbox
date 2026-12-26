import {$, api, askToConfirm, toast} from './dom.js'
import {qrSvg} from './invite.js'
import {setSettingsSummary} from './settings.js'
import {onOff} from './settings-routes.js'
import {NO_RESPONSE} from './status-text.js'

export const wireAppLogin = () => {
  $('app-login-on').addEventListener('click', () => change('POST', 'tvheadend-login'))
  $('app-login-reset').addEventListener('click', () => change('POST', 'tvheadend-login/reset'))
  $('app-login-off').addEventListener('click', confirmTurnOff)
}

export const loadAppLogin = async () => {
  renderAppLogin(await api('GET', 'tvheadend-login').catch(() => null))
}

export const appLoginStateText = (login) => {
  if (!login) return NO_RESPONSE
  if (login.state === 'working') return 'Setting up the login…'
  if (login.state === 'failed') {
    return 'The login was not set up. Check that live TV works, then turn it on again.'
  }
  if (login.state === 'changed') {
    return 'This login was changed in TVHeadend, so these details may no longer work. ' +
      'Choose New password to fix it.'
  }
  if (login.state === 'on' && !login.password) {
    return 'On. To see the details, open Settings again and type the PIN.'
  }
  if (login.state === 'on') {
    return 'Enter these details in the other app. They work on your home network only.'
  }
  return 'Apps such as Freetvarr and Kodi on your home network can list, play and set ' +
    'recordings with their own login to the recorder.'
}

export const hasAppLogin = (login) => ['on', 'changed'].includes(login?.state) &&
  Boolean(login.password)

const renderAppLogin = (login) => {
  const shown = hasAppLogin(login)
  const isOn = ['on', 'changed'].includes(login?.state)
  setSettingsSummary('other-apps', onOff(isOn))
  $('app-login-state').textContent = appLoginStateText(login)
  $('app-login-details').hidden = !shown
  $('app-login-on').hidden = isOn || login?.state === 'working'
  $('app-login-reset').hidden = !shown
  $('app-login-off').hidden = !shown
  if (!shown) return
  $('app-login-address').textContent = login.address || 'Not connected'
  $('app-login-username').textContent = login.username
  $('app-login-password').textContent = login.password
  showAddressCode(login.address)
}

const showAddressCode = (address) => {
  const box = $('app-login-qr')
  box.hidden = !address
  if (box.dataset.address === (address || '')) return
  box.dataset.address = address || ''
  box.replaceChildren(...(address ? [qrSvg(address, 'QR code of the recorder address')] : []))
}

const change = async (method, path) => {
  try {
    renderAppLogin(await api(method, path))
  } catch (error) {
    toast(error.message)
  }
}

const confirmTurnOff = () => askToConfirm({
  title: 'Turn off the login for other apps?',
  body: 'Apps that use this login lose their access to recordings and live TV.',
  action: 'Turn off',
  onConfirm: () => change('DELETE', 'tvheadend-login'),
})
