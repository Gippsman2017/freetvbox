import {execFile} from 'node:child_process'
import {arpTable, findBoxes, portState, PORT} from './discover.js'
import {knownBoxes, loadBoxState, saveBoxState} from './state.js'

export const FREETVBOX_PORTS = [22, 23, 9981, 9990]
export const BETWEEN_WIFI_CHECKS_MS = 60000

const REPLY_MS = 1500
const PING = {
  win32: (host) => ['-n', '1', '-w', String(REPLY_MS), host],
  darwin: (host) => ['-c', '1', '-t', '2', host],
}
const LINUX_PING = (host) => ['-c', '1', '-W', '2', host]

export const isOnFetchOverWifi = async ({wifiMac, find = findBoxes, readArp = arpTable,
  replies = answersNow, stateOf = portState}) => {
  const wanted = normalMac(wifiMac)
  if (!wanted) return false
  const boxes = await find()
  const host = hostOf({table: await readArp(), mac: wanted})
  if (!host || boxes.some((found) => found.host === host)) return false
  if (!await replies({host})) return false
  if (hostOf({table: await readArp(), mac: wanted}) !== host) return false
  const states = await Promise.all(FREETVBOX_PORTS.map((port) =>
    stateOf({host, port, timeoutMs: REPLY_MS})))
  return !states.includes(PORT.open) && states.includes(PORT.refused) && await replies({host})
}

export const findReturnedBoxes = async ({presentMacs = [], readBoxes = knownBoxes,
  onWifi = isOnFetchOverWifi, pause = sleep}) => {
  const present = presentMacs.map(normalMac)
  const onFetch = async (boxes) => {
    const passed = []
    for (const saved of boxes) {
      if (await onWifi({wifiMac: saved.wifiMac}).catch(() => false)) passed.push(saved)
    }
    return passed
  }
  const missing = (await readBoxes()).filter(({mac, wifiMac}) => mac && wifiMac &&
    !present.includes(normalMac(mac)))
  const first = await onFetch(missing)
  if (!first.length) return []
  await pause(BETWEEN_WIFI_CHECKS_MS)
  return (await onFetch(first)).map(({mac}) => ({mac, by: 'wifi'}))
}

export const rememberWifiMac = async ({shell, loadState = loadBoxState,
  saveState = saveBoxState}) => {
  const {output} = await shell.run('cat /sys/class/net/eth0/address; ' +
    'cat /sys/class/net/wlan0/address 2>/dev/null')
  const [mac, wifiMac] = output.split('\n').map(normalMac)
  if (!mac || !wifiMac) return
  const state = await loadState(mac)
  if (!state || state.wifiMac === wifiMac) return
  await saveState({mac, state: {...state, wifiMac}})
}

export const normalMac = (text) => {
  const parts = String(text ?? '').trim().split(/[:-]/)
  if (parts.length !== 6 || !parts.every((part) => /^[0-9a-f]{1,2}$/i.test(part))) return null
  const mac = parts.map((part) => part.padStart(2, '0').toLowerCase()).join(':')
  return /^(00:){5}00$|^(ff:){5}ff$/.test(mac) ? null : mac
}

export const hostOf = ({table, mac}) => String(table ?? '').split('\n')
  .map((line) => ({
    host: /\b\d{1,3}(?:\.\d{1,3}){3}\b/.exec(line)?.[0],
    mac: normalMac(/(?:^|\s)((?:[0-9a-f]{1,2}[:-]){5}[0-9a-f]{1,2})(?=\s|$)/i.exec(line)?.[1]),
  }))
  .find((entry) => entry.host && entry.mac === mac)?.host ?? null

const answersNow = ({host, platform = process.platform}) => new Promise((resolve) => {
  const args = (PING[platform] ?? LINUX_PING)(host)
  execFile('ping', args, {timeout: REPLY_MS * 2, windowsHide: true},
    (_error, stdout) => resolve(/ttl[=:]/i.test(String(stdout))))
})

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
