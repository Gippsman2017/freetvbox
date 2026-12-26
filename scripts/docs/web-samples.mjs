import {readFileSync} from 'node:fs'
import {withSurfShow} from './surf-show.mjs'

const GUIDE_SAMPLES = new URL('../../ui/host/guide-samples.h', import.meta.url)
const HOUR = 60 * 60
const DAY = 24 * HOUR
const HD_BYTES_PER_SECOND = 7.2e5
const SD_BYTES_PER_SECOND = 4.4e5
const FAVOURITES = [2, 7, 10, 11, 92]
const RECORDING_NOW = {channel: 7, title: 'Test Cricket'}
const SCHEDULED_NEXT = {channel: 2, title: 'Hard Quiz'}

export const docsSamples = (now) => {
  const {channels, events} = guideSamples(now)
  return {
    channels,
    events: events.map(({description, ...event}) => event),
    recordings: RECORDINGS.map((recording, index) => recordingOf({recording, index, now})),
    scheduled: scheduledOf(events),
    favourites: FAVOURITES,
    descriptionOf: ({id}) => events.find((event) => event.id === id).description,
    games: GAMES.map((game) => gameOf({...game, now})),
    status: STATUS,
    lockedKidsMenu: {...KIDS_MENU, lock_on: true, locked: true, locked_now: true, bedtime: true},
    replies: {
      'kids-menu': KIDS_MENU,
      agents: agentsOf(now),
      signal: SIGNAL,
      streams: {streams: []},
      'internet-speed': {state: 'idle'},
      'backup/last': {},
    },
  }
}

const gogglebox = (episode, age, seconds = 4575) =>
  ['Gogglebox Australia', `Episode ${episode} of Season 23`, '10 HD', age, seconds]

const traitors = (episode, age) =>
  ['The Traitors', `Episode ${episode} of Season 3`, '10 HD', age, 4200]

const RECORDINGS = [
  ['ABC News', '', 'ABC TV', DAY + 32 * 60, 1800],
  ...[8, 7, 6, 5, 4, 3, 2, 1].map((episode, index) =>
    gogglebox(episode, (1 + index * 7) * DAY + HOUR)),
  ['Muriel\'s Wedding', '', 'SBS ONE HD', 2 * DAY, 6900],
  ...[4, 3, 2, 1].map((episode, index) => traitors(episode, (3 + index) * DAY)),
  ['Australian Story', '', 'ABC TV', 4 * DAY + HOUR, 1800],
  ['The Dish', '', '7two Sydney', 6 * DAY + HOUR, 6240],
  ['Paddington 2', '', '9GemHD Sydney', 9 * DAY, 6900],
  ['Hard Quiz', 'Big Brains special', 'ABC TV', 12 * DAY, 1800],
  ['Hard Quiz', 'Episode 11', 'ABC TV', 13 * DAY, 1800],
  ['Hard Quiz', 'Episode 10', 'ABC TV', 14 * DAY, 1800],
]

const recordingOf = ({recording: [title, subtitle, channel, age, duration], index, now}) => ({
  uuid: `recording-${index}`, title, subtitle, episode: '', channel, start: now - age, duration,
  size: duration * (isHd(channel) ? HD_BYTES_PER_SECOND : SD_BYTES_PER_SECOND), protected: false,
})

const GAMES = [
  {file: 'Thwaite.nes', name: 'Thwaite', system: 'NES', bytes: 40976, added: 6 * DAY, played: 0},
  {file: 'Libbet and the Magic Floor.gb', name: 'Libbet and the Magic Floor', system: 'Game Boy',
    bytes: 32768, added: 6 * DAY, played: DAY},
]

const gameOf = ({added, played, now, ...game}) =>
  ({...game, added: now - added, last_played: played ? now - played : 0})

const STATUS = {
  freetvboxd: {version: '1.0.0', settings: {clock: '12'}, tailnet: {state: 'off'},
    tuners: [
      {tuner: 1, state: 'live', frequency: 226.5e6},
      {tuner: 2, state: 'streaming', frequency: 177.5e6},
      {tuner: 3, state: 'idle', frequency: 0},
      {tuner: 4, state: 'idle', frequency: 0},
    ],
    developer: {enabled: false},
    update: {previous: '', state: 'idle'}},
  tvheadend: {sw_version: '4.3-2400~g'},
  network: {kind: 'wifi', ssid: 'Home Wi-Fi', address: '192.168.1.50'},
  disk: {free_bytes: 907e9, total_bytes: 1e12},
}

const KIDS_MENU = {
  available: true, lock_on: false, wait_seconds: 0, opens: 'from_menu', locked: false, locked_now: false,
  exit_buttons: 'menu_text', rating_limit: 'g', channels: ['22', '13'], series: ['Bluey', 'Play School'],
  games: ['snake', 'tennis', 'bricks', 'runner', 'golf', 'racer'], bedtime: false,
  bedtime_weekdays: '19:30', bedtime_weekends: '20:30', morning: '06:00',
}

const signalGroup = (frequency, name, names, strength) => ({frequency, name, names,
  channels: names.split(', ').length, checked: true, checked_seconds_ago: 20, locked: true, strength,
  errors: 0, weak: false})

const SIGNAL = {checking: false, tuner_free: true, groups: [
  signalGroup(226.5e6, 'ABC', 'ABC TV, ABC Entertains, ABC News', 96),
  signalGroup(177.5e6, '7', '7HD Sydney, 7two Sydney', 91),
]}

const agentsOf = (now) => ({enabled: true, delete_allowed: false, agents: [
  {id: 'agent-1', name: 'Claude Code on my laptop', used_at: now - 25 * 60},
  {id: 'agent-2', name: 'Claude Desktop', used_at: now - DAY},
]})

const scheduledOf = (events) => ({
  clock: 12,
  defaults: {start_early: 2, finish_late: 10, keep: 0},
  recordings: events.filter(({mark}) => mark).map((event) => ({uuid: event.recording_uuid,
    title: event.title, channel: event.channel, start: event.start, stop: event.stop,
    recording: event.mark === 'recording', series: event.series, start_early: 2, finish_late: 10})),
  series: [],
  clashes: [],
  priority: [],
})

const guideSamples = (now) => {
  const source = withSurfShow(readFileSync(GUIDE_SAMPLES, 'utf8'))
  const channels = arrayIn(source, 'sample_channels').map(([number, name]) => ({
    uuid: `channel-${number}`, number, name, definition: isHd(name) ? 'hd' : 'sd'}))
  const events = arrayIn(source, 'sample_events')
    .map(([channel, id, start, stop, title, subtitle, description]) => withMark({now,
      number: channels[channel].number, event: {id, channel: channels[channel].uuid, start, stop,
        title, subtitle, description: description || subtitle}}))
  return {channels, events}
}

const withMark = ({now, number, event}) => {
  const matches = ({channel, title}) => channel === number && title === event.title
  const isAiring = event.start <= now && event.stop > now
  const mark = matches(RECORDING_NOW) && isAiring ? 'recording'
    : matches(SCHEDULED_NEXT) && event.start > now ? 'scheduled' : null
  return mark ? {...event, mark, series: true, recording_uuid: `scheduled-${event.id}`} : event
}

const isHd = (name) => /HD\b/.test(name)

const arrayIn = (source, name) => {
  const body = new RegExp(`${name}\\[\\] = \\{\\n([\\s\\S]*?)\\n\\};`).exec(source)?.[1]
  if (!body) throw new Error(`guide-samples.h changed: no ${name}`)
  const joined = body.replace(/"\s*\n\s*"/g, '').replace(/,\s*$/, '')
  return JSON.parse(`[${joined.replace(/"(?:[^"\\]|\\.)*"|[{}]/g, (token) =>
    ({'{': '[', '}': ']'})[token] ?? token)}]`)
}
