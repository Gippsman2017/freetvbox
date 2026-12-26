import {DATA_DIR} from './box.js'
import {readBoxSetting, writeBoxSetting} from './waiting-settings.js'
import {matchChannel, matchByName, guideMatch, fetchGuideId, channelKey} from './fetch-channels.js'

export const FAVOURITES_FILE = `${DATA_DIR}/favourites.txt`

export const favouritesPlan = ({sources, context}) => {
  const ids = (sources.localSettings.GEN2_FAVORITE_CHANNELS || []).map(String)
  const known = knownChannels(sources)
  const named = new Map(sources.lastWatched.map((entry) => [fetchGuideId(entry.id), entry.title]))
  return ids.map((fetchId, position) => {
    const guideId = fetchGuideId(fetchId)
    const fact = known.get(fetchId) || known.get(guideId)
    const name = fact?.name || named.get(guideId) || null
    const match = (fact && matchChannel(context.index, fact)) ||
      (name && matchByName(context.index, name)) ||
      guideMatch({fetchTitles: sources.guideTitles.get(guideId), guideTitles: context.guideTitles,
        index: context.index})
    return {
      position, fetchId, fetchName: name,
      fetchNumber: fact?.lcn || null,
      fetchShows: (sources.guideShows?.get(guideId) || []).slice(0, SHOWS_TO_NAME),
      channel: match?.channel || null,
      by: match?.by || null,
      candidates: match?.candidates || [],
      score: match?.score ?? null,
      needsChoice: Boolean(match && match.candidates.length > 1 &&
        !['service', 'number'].includes(match.by) && !sameChannelName(match.candidates)),
    }
  })
}

export const favouritesText = (plan) => {
  const seen = new Set()
  return plan.filter((entry) => entry.channel)
    .filter((entry) => !seen.has(entry.channel.uuid) && seen.add(entry.channel.uuid))
    .map(({channel}) => [channel.uuid, channel.number, cleanName(channel.name)].join('\t'))
    .map((line) => `${line}\n`).join('')
}

export const readFavourites = async ({shell}) => {
  const {output} = await readBoxSetting({shell, name: 'favourites.txt'})
  return output.split('\n').filter((line) => line.includes('\t'))
}

export const writeFavourites = ({shell, text}) =>
  writeBoxSetting({shell, name: 'favourites.txt', text})

const knownChannels = (sources) => {
  const known = new Map()
  for (const row of [...sources.recordings, ...sources.seriesTags]) {
    if (!row?.channelId || !row.channelNumber) continue
    const fact = {lcn: Number(row.channelNumber), name: row.channelName || ''}
    known.set(String(row.channelId), fact)
    if (!known.has(fetchGuideId(row.channelId))) known.set(fetchGuideId(row.channelId), fact)
  }
  return known
}

const SHOWS_TO_NAME = 2

export const sameChannelName = (channels) =>
  new Set(channels.map((channel) => channelKey(channel.name).replace(/hd$/, ''))).size === 1

export const fetchFavouriteWords = ({fetchName, fetchNumber, fetchShows = []}) => {
  if (fetchName) return `was ${fetchName}${fetchNumber ? ` (channel ${fetchNumber})` : ''}`
  if (fetchShows.length) return `showed ${fetchShows.join(' and ')}`
  return null
}

const cleanName = (name) => String(name).replace(/[\t\r\n]+/g, ' ').trim()
