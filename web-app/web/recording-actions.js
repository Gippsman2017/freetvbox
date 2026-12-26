import {api} from './dom.js'

export const BLOCKED_DOWNLOAD = 'Parental controls block this. Watch it on the TV.'

export const downloadAllowed = async (uuid) => {
  try {
    const {locked} = await api('GET', `recordings/${uuid}/locked`)
    return !locked
  } catch {
    return true
  }
}
