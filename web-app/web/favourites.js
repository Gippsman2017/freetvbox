import {api, toast} from './dom.js'
import {toggledFavourites} from './radio-list.js'
import {favouritesStore} from './stores/favourites.js'

export const favouriteIds = async () => (await api('GET', 'favourites')).channels
  .map(({uuid}) => uuid)

export const starLabel = ({name, favourite}) => favourite
  ? `Remove ${name} from favourites`
  : `Add ${name} to favourites`

export const toggleFavourite = async ({uuid, favourite, onChange}) => {
  if (favouritesStore.busy) return
  setBusy(true)
  try {
    const listed = await favouriteIds()
    if (listed.includes(uuid) === Boolean(favourite)) {
      await api('PUT', 'favourites', {channels: toggledFavourites(listed, uuid)})
    }
    setBusy(false)
    await onChange()
  } catch (error) {
    setBusy(false)
    toast(error.message)
  }
}

const setBusy = (busy) => {
  favouritesStore.busy = busy
  for (const star of document.querySelectorAll('.icon-button.star')) star.disabled = busy
}
