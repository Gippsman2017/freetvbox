import {episodeName} from './format.js'

export const RECORDING_COLUMNS = [
  {key: 'show', label: 'Show', valueOf: (recording) => recording.title || 'Untitled'},
  {key: 'episode', label: 'Episode', valueOf: episodeName},
  {key: 'channel', label: 'Channel', valueOf: (recording) => recording.channel || ''},
  {key: 'recorded', label: 'Recorded', valueOf: (recording) => recording.start,
    newestFirst: true},
  {key: 'length', label: 'Length', valueOf: (recording) => recording.duration || 0,
    number: true},
  {key: 'size', label: 'Size', valueOf: (recording) => recording.size || 0, number: true},
]

export const DEFAULT_SORT = {key: 'show', descending: false}

export const nextSort = (current, key) => {
  if (current.key === key) return {key, descending: !current.descending}
  return {key, descending: Boolean(columnOf(key).newestFirst)}
}

export const validSort = (sort) => (RECORDING_COLUMNS.some(({key}) => key === sort?.key)
  ? {key: sort.key, descending: Boolean(sort.descending)}
  : DEFAULT_SORT)

export const sortedRecordingRows = (recordings, sort) => {
  const {valueOf} = columnOf(sort.key)
  const direction = sort.descending ? -1 : 1
  const byColumn = (a, b) => direction * compare(valueOf(a), valueOf(b)) || b.start - a.start
  if (sort.key !== 'show') {
    return [...recordings].sort(byColumn).map((recording) => ({recording, showTitle: true}))
  }
  const groups = new Map()
  for (const recording of [...recordings].sort(byColumn)) {
    const title = valueOf(recording)
    if (!groups.has(title)) groups.set(title, [])
    groups.get(title).push(recording)
  }
  return [...groups.values()].flatMap((group) => group
    .map((recording, index) => ({recording, showTitle: index === 0})))
}

const columnOf = (key) => RECORDING_COLUMNS.find((column) => column.key === key)

const TEXT_ORDER = new Intl.Collator(undefined, {sensitivity: 'base', numeric: true})

const compare = (a, b) => (typeof a === 'number' ? a - b : TEXT_ORDER.compare(a, b))

const CONSOLE_ORDER = ['NES', 'Super Nintendo', 'Game Boy', 'Game Boy Color', 'Game Boy Advance',
  'Mega Drive', 'Master System', 'Game Gear', 'PlayStation', 'Atari 2600']

const consoleRank = ({system}) => {
  const rank = CONSOLE_ORDER.indexOf(system)
  return rank < 0 ? CONSOLE_ORDER.length : rank
}

export const GAME_COLUMNS = [
  {key: 'name', label: 'Game', valueOf: (game) => game.name},
  {key: 'system', label: 'Console', valueOf: consoleRank},
  {key: 'last_played', label: 'Last played', valueOf: (game) => game.last_played || 0,
    newestFirst: true, unsetLast: true},
  {key: 'added', label: 'Added', valueOf: (game) => game.added || 0, newestFirst: true},
  {key: 'bytes', label: 'Size', valueOf: (game) => game.bytes || 0, number: true},
]

export const DEFAULT_GAME_SORT = {key: 'system', descending: false}

export const GAME_SORT_CHOICES = [
  {label: 'By console', sort: {key: 'system', descending: false}},
  {label: 'A–Z', sort: {key: 'name', descending: false}},
  {label: 'Z–A', sort: {key: 'name', descending: true}},
  {label: 'Last played', sort: {key: 'last_played', descending: true}},
  {label: 'Newest first', sort: {key: 'added', descending: true}},
  {label: 'Oldest first', sort: {key: 'added', descending: false}},
]

export const nextGameSort = (current, key) => {
  if (current.key === key) return {key, descending: !current.descending}
  return {key, descending: Boolean(gameColumnOf(key).newestFirst)}
}

export const validGameSort = (sort) => (GAME_COLUMNS.some(({key}) => key === sort?.key)
  ? {key: sort.key, descending: Boolean(sort.descending)}
  : DEFAULT_GAME_SORT)

export const sortedGames = (games, sort) => {
  const {valueOf, unsetLast} = gameColumnOf(sort.key)
  const direction = sort.descending ? -1 : 1
  const byColumn = (a, b) => {
    const [first, second] = [valueOf(a), valueOf(b)]
    if (unsetLast && !first !== !second) return first ? -1 : 1
    return direction * compare(first, second) || byName(a, b)
  }
  return [...games].sort(byColumn)
}

const gameColumnOf = (key) => GAME_COLUMNS.find((column) => column.key === key)

const byName = (a, b) => TEXT_ORDER.compare(a.name, b.name) || a.file.localeCompare(b.file)
