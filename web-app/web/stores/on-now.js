import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {favouriteIds} from '../favourites.js'
import {hasNoAerialChannels} from '../no-channels.js'
import {onNowGuide} from '../on-now.js'
import {refreshStreams} from '../streams.js'

export const onNowStore = reactive({guide: null, favourites: []})

export const refreshOnNow = async () => {
  const [guide, favourites] = await Promise.all([onNowGuide(), favouriteIds()])
  if (hasNoAerialChannels(guide)) await refreshStreams()
  Object.assign(onNowStore, {guide, favourites})
}
