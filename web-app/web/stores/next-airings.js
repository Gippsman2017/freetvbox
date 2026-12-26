import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api} from '../dom.js'
import {refreshScheduled} from './scheduled.js'

const NOT_FOUND = 404
const GONE = [NOT_FOUND, 409]

export const nextAirings = reactive({})

const asked = new Set()
let queue = Promise.resolve()

export const findNextAiring = (uuid) => {
  if (asked.has(uuid)) return queue
  asked.add(uuid)
  queue = queue.then(async () => {
    try {
      const airing = await api('GET', `recordings/${uuid}/next-airing`)
      if (!airing.scheduled) nextAirings[uuid] = airing
    } catch (error) {
      if (error.status !== 404) asked.delete(uuid)
    }
  })
  return queue
}

export const recordNextAiring = async (uuid) => {
  const shown = nextAirings[uuid]
  try {
    await book(shown)
  } catch (error) {
    if (GONE.includes(error.status)) delete nextAirings[uuid]
    if (error.status !== NOT_FOUND) throw error
    const renewed = await api('GET', `recordings/${uuid}/next-airing`).catch(() => null)
    if (!renewed || renewed.scheduled) throw error
    nextAirings[uuid] = renewed
    if (!isSameAiring(renewed, shown)) throw error
    await book(renewed)
  }
  delete nextAirings[uuid]
  refreshScheduled().catch(() => {})
}

const book = ({event_id: id}) => api('POST', `guide/events/${id}/record`)

const isSameAiring = (one, other) => one.start === other.start &&
  one.channel_uuid === other.channel_uuid
