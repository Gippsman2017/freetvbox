import {DATA_DIR} from './box.js'
import {readBoxSetting, writeBoxSetting} from './waiting-settings.js'
import {parseIni, readUserEnv} from './fetch-sources.js'

export const SETTINGS_FILE = `${DATA_DIR}/settings.conf`
export const RESOLUTION_OF_TV_SYSTEM = {13: 1, 7: 2, 5: 3}
export const RESOLUTION_NAMES = ['automatic', '1080p', '1080i', '720p']
export const ZONES_BY_OFFSET = {
  '600/660': 'Australia/Sydney',
  '600/600': 'Australia/Brisbane',
  '570/630': 'Australia/Adelaide',
  '570/570': 'Australia/Darwin',
  '480/480': 'Australia/Perth',
}

export const settingsPlan = ({sources, current = ''}) => {
  const existing = parseIni(current)
  const wanted = wantedSettings(sources)
  return Object.entries(wanted).map(([key, value]) => ({key, value,
    action: existing[key] === undefined ? 'add' : 'keep', current: existing[key] ?? null}))
}

export const wantedSettings = ({userEnv = {}, localSettings = {}, output = {}}) => {
  const captions = localSettings.CAPTIONS?.language
  const subtitlesKnown = typeof userEnv.subtitles === 'boolean' || typeof captions === 'string'
  const subtitlesOn = userEnv.subtitles === true || (Boolean(captions) && captions !== 'Off')
  const resolution = localSettings.AUTO_RESOLUTION === false
    ? RESOLUTION_OF_TV_SYSTEM[Number(output.video_hd_tvsystem)]
    : undefined
  return {
    ...(subtitlesKnown ? {subtitles: subtitlesOn ? 1 : 0} : {}),
    ...(resolution !== undefined ? {resolution} : {}),
  }
}

export const mergedSettings = ({current = '', plan}) => {
  const additions = plan.filter((entry) => entry.action === 'add')
    .map((entry) => `${entry.key}=${entry.value}\n`).join('')
  if (!additions) return null
  const kept = current && !current.endsWith('\n') ? `${current}\n` : current
  return `${kept}${additions}`
}

export const readSettings = async ({shell}) =>
  (await readBoxSetting({shell, name: 'settings.conf'})).output

export const writeSettings = ({shell, text}) =>
  writeBoxSetting({shell, name: 'settings.conf', text})

export const timezoneOf = (userEnv = {}) => {
  const standard = Number(userEnv.time_zone)
  if (!Number.isFinite(standard) || userEnv.time_zone === undefined) return null
  const other = Number(userEnv.time_zone_change ?? standard)
  const offsets = [standard, Number.isFinite(other) ? other : standard].sort((a, b) => a - b)
  return ZONES_BY_OFFSET[offsets.join('/')] || null
}

export const readFetchTimezone = async ({shell}) => timezoneOf(await readUserEnv({shell}))
