const FILTER_NOTES = {hd: 'HD channels only, as set on the TV',
  sd: 'SD channels only, as set on the TV'}
const FAVOURITE_NOTES = {tv: 'Favourite channels only, as set on the TV',
  radio: 'Favourite stations only, as set on the TV'}

export const listedChannels = ({guide, favourites = [], kind}) => {
  const ofKind = guide.channels.filter((channel) => listedKind(channel, kind))
  const favouriteOfKind = ofKind.filter(({uuid}) => favourites.includes(uuid))
  if (favouritesOnly({guide, kind}) && favouriteOfKind.length) {
    return favouriteOfKind.sort(byFavourites(favourites))
  }
  return ofKind
    .filter((channel) => favourites.includes(channel.uuid) || definitionShown(guide, channel))
    .sort(byFavourites(favourites))
}

export const filterNote = ({guide, favourites = [], kind}) => {
  const favouriteOfKind = guide.channels.some((channel) => listedKind(channel, kind) &&
    favourites.includes(channel.uuid))
  if (favouritesOnly({guide, kind}) && favouriteOfKind) return FAVOURITE_NOTES[kind]
  return isRadio(kind) ? '' : FILTER_NOTES[guide.channel_filter] || ''
}

export const guideChannels = (guide, favourites = []) =>
  listedChannels({guide, favourites, kind: 'tv'})

export const radioStations = (guide, favourites = []) =>
  listedChannels({guide, favourites, kind: 'radio'})
    .map((channel) => ({...stationOf(channel, eventsOn(guide.events, channel.uuid), guide.now),
      favourite: favourites.includes(channel.uuid)}))

export const toggledFavourites = (favourites, uuid) => favourites.includes(uuid)
  ? favourites.filter((favourite) => favourite !== uuid)
  : [...favourites, uuid]

const isRadio = (kind) => kind === 'radio'

const listedKind = ({radio, hidden}, kind) => !hidden && Boolean(radio) === isRadio(kind)

const favouritesOnly = ({guide, kind}) => Boolean(isRadio(kind)
  ? guide.favourites_only_radio
  : guide.favourites_only)

const definitionShown = ({channel_filter: filter = 'all'}, {radio, definition}) =>
  radio || filter === 'all' || definition === 'unknown' || definition === filter

const byFavourites = (favourites) => (a, b) =>
  favouriteRank(favourites, a) - favouriteRank(favourites, b)

const favouriteRank = (favourites, {uuid}) => {
  const at = favourites.indexOf(uuid)
  return at < 0 ? favourites.length : at
}

const stationOf = ({uuid, number, name}, events, now) => {
  const airing = events.find(({start, stop}) => start <= now && stop > now)
  const following = events.find(({start}) => start >= (airing ? airing.stop : now))
  return {uuid, number, name, now: airing?.title || '', next: following?.title || ''}
}

const eventsOn = (events = [], uuid) => events
  .filter(({channel}) => channel === uuid)
  .sort((a, b) => a.start - b.start)
