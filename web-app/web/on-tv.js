import {api, toast} from './dom.js'
import {parental} from './parental.js'
import {askForPin, endVisit, waitText} from './pin-ask.js'

export const playOnTv = async ({channel, recording, name}) => {
  const wanted = channel ? {channel} : {recording}
  try {
    if (!await watchOnTv({wanted, name})) return false
    toast(`${name} is playing on the TV`)
    return true
  } catch (error) {
    const wait = error.data?.wait_seconds ?? 0
    toast(wait > 0 ? waitText(wait) : error.message)
    return false
  }
}

export const kidsPinText = (name) =>
  `The kids menu is open on the TV. The PIN opens the full menu, then plays ${name}.`

const watchOnTv = async ({wanted, name}) => {
  try {
    await api('POST', 'watch', wanted)
    return true
  } catch (error) {
    if (!error.data?.kids_menu) throw error
  }
  const pin = await askForPin({title: 'Type the Settings PIN', body: kidsPinText(name)})
  if (!pin) return false
  if (!parental.unlocked) endVisit()
  await api('POST', 'watch', {...wanted, pin})
  return true
}

export const PLAY_LABELS = {tv: 'Watch on TV', radio: 'Listen'}
