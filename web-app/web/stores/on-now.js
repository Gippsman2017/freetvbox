import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {favouriteIds} from '../favourites.js'
import {onNowGuide} from '../on-now.js'

export const onNowStore = reactive({guide: null, favourites: []})

export const refreshOnNow = async () => {
  const [guide, favourites] = await Promise.all([onNowGuide(), favouriteIds()])
  Object.assign(onNowStore, {guide, favourites})
}
