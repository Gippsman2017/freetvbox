import {api} from './dom.js'

const HOUR = 60 * 60
const ON_NOW_HOURS = 3
export const NO_PROGRAMME_INFORMATION = 'No programme information'

export const onNowGuide = () => {
  const now = Math.floor(Date.now() / 1000)
  return api('GET', `guide?from=${now - HOUR}&to=${now + ON_NOW_HOURS * HOUR}`)
}
