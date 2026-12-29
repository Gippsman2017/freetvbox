export const seen = {handlers: new Map(), opened: [], quits: 0}

const anything = () => new Proxy(function () {}, {
  get: (_target, name) => (name === 'then' || typeof name === 'symbol' ? undefined : anything()),
  apply: () => anything()
})

export const app = new Proxy({
  isPackaged: false,
  requestSingleInstanceLock: () => true,
  setPath: () => {},
  getPath: () => process.env.FREETVBOX_USER_DATA,
  on: () => {},
  whenReady: async () => {},
  getGPUInfo: async () => ({}),
  quit: () => { seen.quits += 1 }
}, {get: (target, name) => target[name] ?? anything()})

export const ipcMain = {handle: (channel, handler) => seen.handlers.set(channel, handler)}
export const shell = {openExternal: async (url) => { seen.opened.push(url) }, openPath: async () => {}}
export const powerSaveBlocker = {start: () => 1, stop: () => {}}
export const dialog = {
  showOpenDialog: async () => ({canceled: false, filePaths: ['/chosen/backup.json']}),
  showSaveDialog: async () => ({canceled: false, filePath: '/chosen/report.txt'})
}
export class BrowserWindow {
  constructor() { return anything() }
}
export class Notification {
  static isSupported() { return false }
}
export const [Menu, clipboard, nativeTheme, session] = Array.from({length: 4}, anything)
