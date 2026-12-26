import {api} from './dom.js'

const MOVED_SECONDS = 120
const NOT_FOUND = 404

export const sendForProgramme = async ({method, event, path = '', body}) => {
  const send = (id) => api(method, `guide/events/${id}${path && `/${path}`}`, body)
  try {
    return await send(event.id)
  } catch (error) {
    const moved = error.status === NOT_FOUND && await findMovedProgramme(event)
    if (!moved) throw error
    return send(moved.id)
  }
}

export const cancelBooking = async (recording) => {
  const send = ({uuid}) => api('POST', `scheduled/${uuid}/cancel`)
  try {
    return await send(recording)
  } catch (error) {
    const renewed = error.status === NOT_FOUND && await findRenewedEpisode(recording)
    if (!renewed) throw error
    return send(renewed)
  }
}

const findMovedProgramme = async (event) => {
  const guide = await api('GET', `guide?from=${event.start}&to=${event.stop}`).catch(() => null)
  const found = guide?.events.filter((other) => isSameShow(other, event) &&
    Math.abs(other.start - event.start) < (event.stop - event.start) / 2)
    .sort((a, b) => Math.abs(a.start - event.start) - Math.abs(b.start - event.start))[0]
  return found?.id === event.id ? null : found
}

const findRenewedEpisode = async (recording) => {
  if (!recording.series) return null
  const scheduled = await api('GET', 'scheduled').catch(() => null)
  return scheduled?.recordings.find((other) => other.uuid !== recording.uuid &&
    other.series === recording.series && isSameShow(other, recording) &&
    Math.abs(other.start - recording.start) <= MOVED_SECONDS)
}

const isSameShow = (other, {channel, title}) => other.channel === channel && other.title === title
