import {matchChannel} from './fetch-channels.js'

export const RECORD_UNIQUE_EPISODE = 14
export const SERIES_PRIORITY = 2
export const SAME_SHOW_SUFFIX = '( ?[-:(].*)?$'
export const REGEX_SYNTAX = '.*+?^${}()|[]\\'

export const seriesPlan = ({seriesTags, rules, context}) => seriesTags
  .filter((tag) => tag?.name)
  .map((tag) => {
    const match = matchChannel(context.index, {lcn: tag.channelNumber, name: tag.channelName, preferHd: true})
    const base = {fetchId: String(tag.id), name: tag.name, fetchChannel: tag.channelName,
      lcn: Number(tag.channelNumber) || null, channel: match?.channel || null}
    if (!match) return {...base, action: 'skip', reason: 'no-channel'}
    const existing = rules.find((rule) => rule.channel === match.channel.uuid &&
      String(rule.name || '').toLowerCase() === tag.name.toLowerCase())
    if (existing) return {...base, action: 'skip', reason: 'exists'}
    return {...base, action: 'create', conf: autorecConf({tag, channel: match.channel,
      configUuid: context.dvrConfig})}
  })

export const autorecConf = ({tag, channel, configUuid}) => ({
  enabled: true,
  name: tag.name,
  title: anchoredTitle(tag.name),
  fulltext: false,
  channel: channel.uuid,
  start: 'Any',
  start_window: 'Any',
  weekdays: [1, 2, 3, 4, 5, 6, 7],
  start_extra: minutesOf(tag.leadTime),
  stop_extra: minutesOf(tag.lagTime),
  pri: SERIES_PRIORITY,
  record: RECORD_UNIQUE_EPISODE,
  ...(Number(tag.episodesToKeep) > 0 ? {maxcount: Number(tag.episodesToKeep)} : {}),
  ...(configUuid ? {config_name: configUuid} : {}),
  comment: `freetvbox fetch-import ${tag.id}${rankNote(tag.priority)}`,
})

export const anchoredTitle = (title) =>
  `^${[...title].map((character) => REGEX_SYNTAX.includes(character) ? `\\${character}` : character)
    .join('')}${SAME_SHOW_SUFFIX}`

export const createSeriesRules = async ({client, plan}) => {
  const results = []
  for (const entry of plan.filter((item) => item.action === 'create')) {
    const outcome = await client.call('dvr/autorec/create', {conf: entry.conf})
      .then(() => 'created', () => 'tvheadend-refused')
    results.push({...entry, outcome})
  }
  return results
}

const rankNote = (priority) => Number(priority) > 0 ? ` rank ${Number(priority)}` : ''

const minutesOf = (milliseconds) => Math.max(0, Math.ceil((Number(milliseconds) || 0) / 60000))
