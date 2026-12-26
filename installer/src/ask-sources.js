import os from 'node:os'
import path from 'node:path'
import {readBackupFile} from './backup-file.js'
import {fileSource} from './install-choices.js'
import {FETCH_TITLE, FILE_CONTENTS, FILE_QUESTION, OTHERS_STAY, RECORDINGS_TITLE, SOURCE_TITLE,
  answersFor, fetchSettingRows, firstSource, firstTicks, hasSourceChoice, nothingToBring, recordingRows,
  sourceNote, sourceRows} from './source-choice.js'

const LEFT_OUT_STAYS = 'Anything you leave out stays on the hard drive.'
const FILE_PATH_QUESTION = 'Type the path of the backup file, or press Enter to go back: '

export const askSources = async ({ui, sources: found, backup: given = null,
  readFile = readBackupFile}) => {
  const state = {backup: given, sources: {...found, file: given && fileSource(given)}, ticks: firstTicks(found)}
  const setFile = (backup) => {
    Object.assign(state, {backup, sources: {...state.sources, file: fileSource(backup)}})
    return 'file'
  }
  const finish = (source) => {
    const {backup, sources, ticks} = state
    showNote({ui, sources, source, ticks})
    return {answers: answersFor({sources, source, ticks}), sources,
      backup: source === 'file' ? backup : null}
  }
  if (!hasSourceChoice(state.sources)) return askFirstInstall({ui, state, setFile, readFile, finish})
  if (recordingRows(state.sources).length) {
    ui.title(RECORDINGS_TITLE)
    ui.info(LEFT_OUT_STAYS)
    await askTicks({ui, ticks: state.ticks, rows: recordingRows(state.sources)})
  }
  const hasOneSource = sourceRows(state.sources).length === 1
  const source = given ? 'file' : hasOneSource ? firstSource(state.sources)
    : await askSource({ui, state, setFile, readFile})
  if (source === 'fetch') {
    await askTicks({ui, ticks: state.ticks, rows: fetchSettingRows(state.sources)})
  }
  return finish(source)
}

const askFirstInstall = async ({ui, state, setFile, readFile, finish}) => {
  const rows = [...recordingRows(state.sources), ...fetchSettingRows(state.sources)]
  if (rows.length) {
    ui.title(FETCH_TITLE)
    ui.info(LEFT_OUT_STAYS)
    await askTicks({ui, ticks: state.ticks, rows})
  } else {
    ui.info(nothingToBring(state.sources))
  }
  const backup = ui.interactive() ? await askFirstFile({ui, readFile}) : null
  return finish(backup ? setFile(backup) : firstSource(state.sources))
}

const askFirstFile = async ({ui, readFile}) => {
  ui.info(FILE_CONTENTS)
  for (;;) {
    const typed = await ui.ask(`${FILE_QUESTION} Type its path, or press Enter to go on: `)
    if (!typed) return null
    const backup = await readTyped({ui, typed, readFile})
    if (backup) return backup
  }
}

const askSource = async ({ui, state, setFile, readFile}) => {
  ui.title(SOURCE_TITLE)
  ui.info(OTHERS_STAY)
  const rows = sourceRows(state.sources)
  const first = rows.findIndex(({id}) => id === firstSource(state.sources))
  for (;;) {
    const {id, title} = rows[await ui.choose('Type a number:',
      rows.map((row) => `${row.title}. ${row.detail}`), first)]
    if (id !== 'file') {
      ui.info(`Settings: ${title}.`)
      return id
    }
    const typed = await ui.ask(FILE_PATH_QUESTION)
    const backup = typed ? await readTyped({ui, typed, readFile}) : null
    if (backup) return setFile(backup)
  }
}

const askTicks = async ({ui, ticks, rows}) => {
  for (const {key, title, detail, ifForgotten} of rows) {
    if (detail) ui.info(`${title}: ${detail}${ifForgotten ? ` Answer n if ${ifForgotten}` : ''}`)
    ticks[key] = await ui.confirm(`${title}?`, key, {isYes: ticks[key] !== false})
  }
}

const readTyped = async ({ui, typed, readFile}) => {
  try {
    return await readFile(typedPath(typed))
  } catch (error) {
    ui.warn(error.code === 'ENOENT' ? 'There’s no file at that path.' : error.message)
    return null
  }
}

export const typedPath = (typed, {home = os.homedir(), platform = process.platform} = {}) => {
  const quoted = /^(['"])(.*)\1$/.exec(typed.trim())
  const plain = quoted ? quoted[2]
    : platform === 'win32' ? typed.trim() : typed.trim().replace(/\\(.)/g, '$1')
  return plain.startsWith('~/') ? path.join(home, plain.slice(2)) : plain
}

const showNote = ({ui, sources, source, ticks}) => {
  if (!hasSourceChoice(sources)) return
  const {kind, lines} = sourceNote({sources, source, ticks})
  for (const line of lines) (kind === 'warning' ? ui.warn : ui.info)(line)
}
