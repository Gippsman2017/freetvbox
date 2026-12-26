import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api} from '../dom.js'

const SIGNAL_POLL_MS = 2000
const SPEED_POLL_MS = 1000

export const statusChecks = reactive({signal: null, speed: null})

export const refreshStatusChecks = () =>
  Promise.all([refreshSignal(), refreshSpeed()]).catch(() => {})

export const checkAgain = async () => {
  statusChecks.signal = await api('POST', 'status/check')
  pollSignal()
}

export const testSpeed = async () => {
  statusChecks.speed = await api('POST', 'internet-speed')
  pollSpeed()
}

const refreshSignal = async () => {
  statusChecks.signal = await api('GET', 'signal')
  if (statusChecks.signal.checking) pollSignal()
}

const refreshSpeed = async () => {
  statusChecks.speed = await api('GET', 'internet-speed')
  if (statusChecks.speed.state === 'testing') pollSpeed()
}

const later = ({key, wait, read}) => {
  clearTimeout(later[key])
  later[key] = setTimeout(() => read().catch(() => {}), wait)
}

const pollSignal = () => later({key: 'signal', wait: SIGNAL_POLL_MS, read: refreshSignal})

const pollSpeed = () => later({key: 'speed', wait: SPEED_POLL_MS, read: refreshSpeed})
