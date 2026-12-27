import {app, BrowserWindow, Menu, Notification, clipboard, dialog, ipcMain, nativeTheme, powerSaveBlocker,
  session, shell} from 'electron'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath, pathToFileURL} from 'node:url'
import {createController} from './controller.js'
import {realCore, reachCore} from './core.js'
import {createFakeCore} from './fake-core.js'
import {finishNotice} from './finish-notice.js'
import {closeWords} from './renderer/stopped-words.js'
import {createLaunchGuard} from './launch-guard.js'
import {createInstallAccessRecord, grantSandboxReadAccess} from './install-access.js'
import {REPAIR_LABEL} from '../../installer/src/ownership.js'
import {STATE_ROOT} from '../../installer/src/state.js'

const LINKS = {
  help: 'https://furey.github.io/freetvbox/install',
  command: 'https://furey.github.io/freetvbox/install#via-the-command-line',
  ownership: 'https://furey.github.io/freetvbox/faq#is-my-box-mine-to-change',
  drive: 'https://furey.github.io/freetvbox/hard-drive',
  serviceMode: 'https://furey.github.io/freetvbox/service-mode',
  newest: 'https://github.com/furey/freetvbox/releases/latest'
}
const SHOW_FALLBACK_MS = 10000
const GPU_FALLBACKS = [
  () => null,
  () => app.disableHardwareAcceleration(),
  () => {
    app.disableHardwareAcceleration()
    app.commandLine.appendSwitch('disable-gpu-sandbox')
  }
]
const distDir = path.dirname(fileURLToPath(import.meta.url))
const rendererPage = path.join(distDir, 'renderer', 'index.html')
const rendererUrl = pathToFileURL(rendererPage).href

const state = {window: null, launchGuard: null, rung: 0, blocker: null, closingAfterRun: false, notification: null}

const main = () => {
  if (process.env.FREETVBOX_USER_DATA) app.setPath('userData', process.env.FREETVBOX_USER_DATA)
  if (!app.requestSingleInstanceLock()) return app.quit()
  beginLaunch()
  repairInstallFolderAccess()
  app.enableSandbox()
  app.setAboutPanelOptions({
    applicationName: 'Freetvbox Installer',
    applicationVersion: APP_VERSION,
    copyright: 'Free and open source under the GPL-3.0-or-later licence.',
    credits: 'Freetvbox is an independent project. It is not made, endorsed, or supported by ' +
      'Fetch TV. The Figtree font is under the SIL Open Font Licence 1.1. ' +
      'The music of the channel search is “Local Forecast – Elevator” by Kevin MacLeod ' +
      '(incompetech.com), licensed under CC BY 4.0.'
  })
  app.on('second-instance', focusWindow)
  app.on('window-all-closed', () => app.quit())
  app.on('web-contents-created', (_event, contents) => lockDownContents(contents))
  app.whenReady().then(start)
}

const start = () => {
  nativeTheme.themeSource = 'dark'
  blockRemoteRequests()
  Menu.setApplicationMenu(buildMenu())
  const controller = createController({
    core: usesFakeBox() ? createFakeCore() : {...realCore, ...reachCore},
    appVersion: APP_VERSION,
    emit: (event) => send('run:event', event),
    writeClipboard: (text) => clipboard.writeText(text)
  })
  registerIpc(controller)
  state.window = createWindow(controller)
}

const usesFakeBox = () => process.env.FREETVBOX_FAKE_BOX === '1' && !app.isPackaged

const createWindow = (controller) => {
  const window = new BrowserWindow({
    useContentSize: true,
    width: 1000,
    height: 820,
    minWidth: 760,
    minHeight: 640,
    title: 'Freetvbox Installer',
    show: false,
    autoHideMenuBar: true,
    backgroundColor: '#0b1117',
    webPreferences: {
      preload: path.join(distDir, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      webSecurity: true,
      autoplayPolicy: 'no-user-gesture-required',
      spellcheck: false
    }
  })
  window.once('ready-to-show', () => showWindow(window))
  window.on('close', (event) => confirmCloseDuringRun({event, window, controller}))
  setTimeout(() => {
    if (!window.isDestroyed() && !window.isVisible()) showWindow(window)
  }, SHOW_FALLBACK_MS)
  window.loadFile(rendererPage).catch(() => null)
  return window
}

const showWindow = (window) => {
  if (window.isDestroyed()) return
  if (process.env.FREETVBOX_QUIET_WINDOW === '1' && !app.isPackaged) window.showInactive()
  else window.show()
  state.launchGuard.succeed(state.rung)
}

const beginLaunch = () => {
  state.launchGuard = createLaunchGuard({folder: app.getPath('userData'),
    maxRung: GPU_FALLBACKS.length - 1, electronVersion: process.versions.electron})
  const {rung, failedStarts} = state.launchGuard.begin(process.pid)
  state.rung = failedStarts > 0 ? Math.min(rung + 1, GPU_FALLBACKS.length - 1) : rung
  if (state.rung !== rung) state.launchGuard.keepRung(state.rung)
  GPU_FALLBACKS[state.rung]()
}

const repairInstallFolderAccess = () => {
  if (process.platform !== 'win32' || !app.isPackaged) return
  const record = createInstallAccessRecord({folder: app.getPath('userData'),
    electronVersion: process.versions.electron})
  if (record.alreadyRepaired()) return
  record.markRepaired()
  grantSandboxReadAccess(path.dirname(process.execPath))
}

const registerIpc = (controller) => {
  handle('app:info', async () => ({version: APP_VERSION, platform: process.platform,
    folder: shownFolder(), fake: usesFakeBox()}))
  handle('boxes:find', () => controller.findBoxes())
  handle('boxes:connect', ({address}) => controller.connect({address}))
  handle('boxes:nearby', () => controller.hasNearbyBox())
  handle('address:leftover', () => controller.leftoverAddress())
  handle('boxes:reach', ({address, isReachable}) => controller.reach({address,
    isReachable: isReachable === true}))
  handle('boxes:find-hidden', () => controller.findHidden())
  handle('boxes:cancel-reach', async () => controller.cancelReach())
  handle('box:check', ({host}) => controller.checkBox({host: String(host ?? '')}))
  handle('box:fetch', ({host, mac}) => controller.goBackToFetch({host: String(host ?? ''),
    mac: textOrNull(mac)}))
  handle('box:facts', ({host, mac, mayAsk}) => controller.readFacts({host: String(host ?? ''),
    mac: textOrNull(mac), mayAsk: mayAsk === true}))
  handle('boxes:returned', ({macs}) => controller.cleanUpReturned({
    macs: Array.isArray(macs) ? macs.filter((mac) => typeof mac === 'string') : []}))
  handle('backup:choose', async () => controller.chooseBackup({file: await pickBackupFile()}))
  handle('kept:delete', ({host, mac}) => controller.deleteKept({host: String(host ?? ''),
    mac: textOrNull(mac)}))
  handle('run:start', async (args) => {
    const run = runArgs(args)
    const reply = await runWithBlocker(() => controller.run(run))
    callBack(finishNotice({action: run.action, reply}))
    return reply
  })
  handle('run:stop-waiting', async () => controller.stopWaiting())
  handle('prompt:answer', ({id, answer}) => controller.answerPrompt({id: Number(id), answer}))
  handle('details:copy', async () => {
    controller.details()
    return {}
  })
  handle('link:open', async ({name}) => {
    const url = Object.hasOwn(LINKS, name) ? LINKS[name] : null
    if (!url) return {error: 'unknown-link'}
    await shell.openExternal(url)
    return {}
  })
  handle('app:quit', async () => {
    app.quit()
    return {}
  })
}

const callBack = (notice) => {
  if (!notice || !state.window || state.window.isDestroyed() || state.window.isFocused()) return
  state.window.flashFrame(true)
  if (!Notification.isSupported()) return
  state.notification = new Notification(notice)
  state.notification.on('click', focusWindow)
  state.notification.show()
}

const pickBackupFile = async () => {
  const {canceled, filePaths} = await dialog.showOpenDialog(state.window, {
    title: 'Choose a backup file', properties: ['openFile'],
    filters: [{name: 'Freetvbox backup', extensions: ['json']}]})
  return canceled ? null : filePaths[0]
}

const shownFolder = () => {
  const home = os.homedir()
  return process.platform !== 'win32' && STATE_ROOT.startsWith(`${home}/`)
    ? STATE_ROOT.replace(home, '~')
    : STATE_ROOT
}

const textOrNull = (value) => (typeof value === 'string' ? value : null)

const runArgs = ({host, mac, action, keep, answers, level, checkAgain, isCarryingOn}) => ({
  host: String(host ?? ''),
  mac: textOrNull(mac),
  action: String(action ?? ''),
  keep: keep !== false,
  level: textOrNull(level),
  checkAgain: checkAgain === true,
  isCarryingOn: isCarryingOn === true,
  answers: answers && typeof answers === 'object' ? answers : {}
})

const runWithBlocker = async (action) => {
  state.blocker = powerSaveBlocker.start('prevent-app-suspension')
  try {
    return await action()
  } finally {
    powerSaveBlocker.stop(state.blocker)
    state.blocker = null
  }
}

const confirmCloseDuringRun = async ({event, window, controller}) => {
  if (!controller.isRunning() || state.closingAfterRun) return
  event.preventDefault()
  const {response} = await dialog.showMessageBox(window, {
    type: 'warning',
    buttons: ['Keep going', 'Close anyway'],
    defaultId: 0,
    cancelId: 0,
    ...closeWarning({action: controller.runningAction(), index: controller.runningStep()})
  })
  if (response !== 1) return
  state.closingAfterRun = true
  window.close()
}

const closeWarning = ({action, index}) => {
  if (action === 'back-to-fetch') {
    return {message: 'The installer is still working on the box.',
      detail: 'It sets the box to start the Fetch software. That takes less than a minute.'}
  }
  if (action === 'drive') {
    return {message: 'The hard drive set-up is still running.',
      detail: 'If you close now, the box can still finish it. Leave the box on for 5 minutes, ' +
        'then open the installer and start again.'}
  }
  if (['uninstall', 'finish', 'follow'].includes(action)) {
    return {message: 'The uninstall is still running.',
      detail: 'If you close now, the saved password for the box stays on this computer. To check on the ' +
        `box later, open the installer and choose “${REPAIR_LABEL}”.`}
  }
  if (action === 'bring-in') {
    return {message: 'Your recordings and settings are still coming in.',
      detail: 'If you close now, some can be left on the hard drive. To bring them in, open the ' +
        `installer and choose “${REPAIR_LABEL}”.`}
  }
  return closeWords({action, index})
}

const handle = (channel, handler) => {
  ipcMain.handle(channel, async (event, args = {}) => {
    if (!isTrustedSender(event)) throw new Error('Untrusted sender')
    return handler(typeof args === 'object' && args !== null ? args : {})
  })
}

const isTrustedSender = (event) =>
  comparableUrl(event.senderFrame?.url ?? '') === comparableUrl(rendererUrl)

const comparableUrl = (url) => {
  const withoutQuery = decodeURI(url.split(/[?#]/)[0])
  return process.platform === 'win32' ? withoutQuery.toLowerCase() : withoutQuery
}

const send = (channel, payload) => {
  if (state.window && !state.window.isDestroyed()) state.window.webContents.send(channel, payload)
}

const focusWindow = () => {
  if (!state.window || state.window.isDestroyed()) return
  if (state.window.isMinimized()) state.window.restore()
  state.window.focus()
}

const lockDownContents = (contents) => {
  contents.on('will-navigate', (event) => event.preventDefault())
  contents.on('will-attach-webview', (event) => event.preventDefault())
  contents.setWindowOpenHandler(() => ({action: 'deny'}))
}

const blockRemoteRequests = () => {
  session.defaultSession.setPermissionRequestHandler((_contents, _permission, callback) =>
    callback(false))
  session.defaultSession.setPermissionCheckHandler(() => false)
  session.defaultSession.webRequest.onBeforeRequest(
    {urls: ['http://*/*', 'https://*/*', 'ws://*/*', 'wss://*/*']},
    (_details, callback) => callback({cancel: true})
  )
}

const buildMenu = () => Menu.buildFromTemplate([
  ...(process.platform === 'darwin' ? [{role: 'appMenu'}] : [{role: 'fileMenu'}]),
  {role: 'editMenu'},
  {role: 'windowMenu'},
  {role: 'help', submenu: [{label: 'Install guide', click: () => shell.openExternal(LINKS.help)}]}
])

main()
