import {KEPT_FORMAT, KEPT_VERSION, STREAM_ID, filenamesOf, keptChannelMatch, linesOf, restoredFiles}
  from './kept-settings.js'

export const unmatchedParts = ({contents, context, rules, ruleUuids, entries = [],
  entryUuids = new Map(), now}) => {
  const matchOf = (uuid, line = {}) => STREAM_ID.test(uuid) ? {uuid}
    : keptChannelMatch(context.index, contents.channels.get(uuid) || line)
  const linesIn = (file, splitter) => linesOf(contents.text[file])
    .map((line) => ({file, line, fields: line.split(splitter)}))
  const confOf = new Map([...contents.rules, ...contents.entries].map(({uuid, conf}) => [uuid, conf]))
  const section = (folder, {uuid, name}) => ({name, section: `${folder}/${uuid}`,
    text: JSON.stringify(confOf.get(uuid))})
  return {
    series: rules.filter(({uuid}) => !ruleUuids.has(uuid))
      .map(({uuid, name}) => section('autorec', {uuid, name: name || 'Untitled'})),
    scheduled: entries.filter((entry) => isLostOneOff({entry, entryUuids}))
      .map(({uuid}) => section('recording', {uuid, name: titleOf(confOf.get(uuid))})),
    favourites: unmatchedFavourites({lines: linesIn('favourites.txt', '\t'), matchOf}),
    reminders: linesIn('reminders.txt', '\t')
      .filter(({fields: [start, , number, , uuid, name]}) =>
        Number(start) > now && !matchOf(uuid, {number, name}))
      .map((item) => ({...item, name: item.fields[6] || 'a reminder with no title'})),
    buttons: linesIn('remote-buttons', '=channel ')
      .filter(({fields: [, uuid]}) => uuid && !matchOf(uuid))
      .map((item) => ({...item, name: buttonName(item.fields[0])})),
    stopped: linesIn('stopped-episodes.txt', ' ')
      .filter(({fields: [, uuid, start]}) => Number(start) > now && !matchOf(uuid))
      .map((item) => ({...item, name: `an episode on ${
        contents.channels.get(item.fields[1])?.name ?? 'an unknown channel'}`})),
    ...damagedParts(contents),
    unread: [...new Set((contents.unread ?? []).map(unreadName))].map((name) => ({name})),
  }
}

const UNREAD_NAMES = {'settings.conf': 'settings', 'favourites.txt': 'favourite channels',
  'hidden-channels.txt': 'hidden channels', 'reminders.txt': 'reminders', 'streams.json': 'streams',
  'progress.txt': 'places in recordings'}

const unreadName = (name) => UNREAD_NAMES[name] ?? (name.startsWith('autorec/') ? 'a series recording'
  : name.startsWith('remote-') ? 'remote buttons' : name)

const damagedParts = ({unreadable, unnamed = []}) => {
  const fileOf = (text) => /"filename":\s*"([^"]+)"/.exec(text)?.[1].split('/').pop()
  const back = new Set(unnamed.map(({conf}) => conf.filename.split('/').pop()))
  const isBack = ({section, text}) => section.startsWith('recording/') &&
    (fileOf(text) ? back.has(fileOf(text)) : back.size > 0)
  return {
    renamed: unnamed.map(({conf}) => ({name: conf.title.eng})),
    unreadable: unreadable.filter((item) => !isBack(item)).map(({section, text}) => ({
      name: fileOf(text) ?? (section.startsWith('autorec/') ? 'a series recording' : 'a recording')})),
  }
}

export const unnamedVideos = ({contents, present}) => {
  const named = new Set(contents.entries.flatMap(({conf}) => filenamesOf(conf)))
  return [...present.keys()].filter((filename) => /\.ts$/.test(filename) && !named.has(filename))
}

export const unnamedEntry = ({filename, savedAt, unreadable, now}) => {
  const text = unreadable.map((item) => item.text).find((damaged) => damaged.includes(`"${filename}"`)) ?? ''
  const numberOf = (field) => Number(new RegExp(`"${field}":\\s*(\\d+)`).exec(text)?.[1]) || null
  const stop = Math.min(numberOf('stop') ?? savedAt, Math.floor(now) - 60)
  const start = Math.min(numberOf('start') ?? stop - UNKNOWN_SECONDS, stop - 1)
  return {uuid: `file:${filename}`, conf: {enabled: true, title: {eng: fileTitle(filename)}, start, stop, start_extra: 0,
    stop_extra: 0, channelname: /"channelname":\s*"([^"\\]+)"/.exec(text)?.[1] ?? 'Unknown channel',
    filename,
    files: [{filename, start, stop}]}}
}

export const fileTitle = (filename) => filename.split('/').pop().replace(/\.ts$/, '')

const UNKNOWN_SECONDS = 3600

export const namesOf = (parts) => Object.fromEntries(Object.entries(parts)
  .map(([part, items]) => [part, items.map(({name}) => name)]))

export const partsOf = ({contents, wanted}) => {
  const isWanted = {recordings: wanted.recordings && contents.hasRecordings,
    settings: wanted.settings && contents.hasSettings}
  const isIn = (name) => isWanted[partOfFile({name, contents})]
  return {...contents,
    text: Object.fromEntries(Object.entries(contents.text).filter(([name]) => isIn(name))),
    rules: isWanted.settings ? contents.rules : [],
    entries: contents.entries.filter(({uuid}) => isIn(`recording/${uuid}`)),
    unreadable: contents.unreadable.filter(({section}) => isIn(section)),
    markers: isWanted.settings ? contents.markers : [],
    dropped: isWanted.settings ? contents.dropped : [],
    wifiNetwork: isWanted.settings ? contents.wifiNetwork : null,
    unread: contents.unread.filter((name) => !name.startsWith('recording/') &&
      isWanted[partOfFile({name, contents})])}
}

export const leftText = ({contents, used, hasFiles, parts}) => {
  const left = {recordings: contents.hasRecordings && !used.recordings && hasFiles,
    settings: contents.hasSettings && !used.settings}
  const items = Object.values(parts).flat().filter(({file, section}) => file || section)
  if (!left.recordings && !left.settings && !items.length) return null
  const files = [...new Set(items.map(({file}) => file).filter(Boolean))]
  const waiting = Object.entries(contents.files).filter(([name]) => !name.startsWith('channel/') &&
    left[partOfFile({name, contents})] && !items.some(({section}) => section === name))
  return [`${KEPT_FORMAT} ${KEPT_VERSION}`, `kept ${contents.kept ?? ''}`,
    ...(items.length || (left.settings && contents.isRest) ? ['rest 1'] : []),
    ...(left.recordings ? ['left recordings'] : []),
    ...(left.settings && !contents.isRest ? ['left settings', ...headerLines(contents)] : []),
    ...[...contents.channels].flatMap(([uuid, channel]) =>
      [`file channel/${uuid}`, `|${JSON.stringify(channel)}`]),
    ...waiting.flatMap(([name, text]) => sectionLines(name, text)),
    ...files.flatMap((file) => [`file ${file}`,
      ...items.filter((item) => item.file === file).map(({line}) => `|${line}`)]),
    ...items.filter(({section}) => section).flatMap(({section, text}) => sectionLines(section, text)),
    'end', ''].join('\n')
}

const headerLines = ({wifiNetwork, dropped, markers, unread}) => [
  ...(wifiNetwork ? [`wifi-network ${wifiNetwork}`] : []),
  ...unread.map((name) => `unread ${name}`),
  ...dropped.map((name) => `dropped ${name}`), ...markers.map((name) => `marker ${name}`)]

const sectionLines = (name, text) =>
  [`file ${name}`, ...text.replace(/\n$/, '').split('\n').map((line) => `|${line}`)]

const RECORDING_FILES = ['progress.txt', 'deleted.txt', 'pinned.txt']

const partOfFile = ({name, contents}) => {
  if (RECORDING_FILES.includes(name)) return 'recordings'
  if (!name.startsWith('recording/') || !contents.hasRecordings) return 'settings'
  const entry = contents.entries.find(({uuid}) => name === `recording/${uuid}`)
  const hasFile = entry ? filenamesOf(entry.conf).length > 0
    : /"filename":\s*"[^"]/.test(contents.files[name] ?? '')
  return hasFile ? 'recordings' : 'settings'
}

export const restFiles = ({contents, context, current, ruleUuids, now}) => {
  const found = restoredFiles({contents, context, current: {}, entryUuids: new Map(), ruleUuids, now})
  const added = {
    ...Object.fromEntries(Object.entries(KEYS_OF_LINES).map(([file, keyOf]) =>
      [file, withNewLines({current: current[file], added: found[file], keyOf})])),
    'remote-buttons': withFreeButtons({current: current['remote-buttons'],
      added: found['remote-buttons']}),
    'recording-priority.txt': linesOf(current['recording-priority.txt']).length
      ? withNewLines({current: current['recording-priority.txt'],
        added: [...ruleUuids.values()].join('\n'), keyOf: (line) => line})
      : undefined,
  }
  return Object.fromEntries(Object.entries(added).filter(([file, text]) =>
    text !== undefined && text !== textOf(linesOf(current[file]))))
}

export const buttonName = (button) => {
  const [name] = button.split(' ')
  const extra = /^extra_(\d+)$/.exec(name)
  return extra ? `Extra button ${extra[1]}` : `${name[0].toUpperCase()}${name.slice(1)} button`
}

const KEYS_OF_LINES = {
  'favourites.txt': (line) => line.split('\t')[0],
  'reminders.txt': (line) => {
    const fields = line.split('\t')
    return `${fields[0]} ${fields[4]}`
  },
  'stopped-episodes.txt': (line) => line,
}

const isLostOneOff = ({entry, entryUuids}) => entry.reason === 'no-channel' ||
  (entry.action === 'create' && !entry.filenames && !entryUuids.has(entry.uuid))

export const doubledFavourites = ({contents, context}) => {
  const taken = new Set()
  return linesOf(contents.text['favourites.txt']).map((line) => line.split('\t'))
    .filter(([uuid, number, name]) => {
      const match = STREAM_ID.test(uuid) ? null
        : keptChannelMatch(context.index, contents.channels.get(uuid) || {number, name})
      const isDoubled = Boolean(match) && taken.has(match.uuid)
      if (match) taken.add(match.uuid)
      return isDoubled
    }).map(([, number, name]) => `${name} (number ${number})`)
}

const unmatchedFavourites = ({lines, matchOf}) => {
  return lines.flatMap((item) => {
    const [uuid, number, name] = item.fields
    const match = matchOf(uuid, {number, name})
    return match ? [] : [{...item, name: name || 'a channel with no name'}]
  })
}

const withNewLines = ({current, added, keyOf}) => {
  const lines = linesOf(current)
  const known = new Set(lines.map(keyOf))
  return textOf([...lines, ...linesOf(added).filter((line) => !known.has(keyOf(line)))])
}

const withFreeButtons = ({current, added}) => {
  const buttonOf = (line) => line.slice(0, line.lastIndexOf('='))
  const wanted = linesOf(added).filter((line) => !line.endsWith('=nothing'))
  const isFree = (line) => !linesOf(current).some((other) =>
    buttonOf(other) === buttonOf(line) && !other.endsWith('=nothing'))
  const free = wanted.filter(isFree)
  const replaced = new Set(free.map(buttonOf))
  return textOf([...linesOf(current).filter((line) => !replaced.has(buttonOf(line))), ...free])
}

export const titleOf = ({title} = {}) => String(typeof title === 'object'
  ? Object.values(title ?? {})[0] ?? '' : title ?? '') || 'Untitled'

const textOf = (lines) => lines.map((line) => `${line}\n`).join('')
