import {askToConfirm, toast} from './dom.js'
import {countText, episodeName, joinWholeFacts, namesText, sizeText} from './format.js'
import {deleteRecordings, deleteRecordingsNow, protectRecordings, readKeepDeleted, recordingsStore,
  restoreRecordings} from './stores/recordings.js'

const FOR_GOOD = 'This can’t be undone.'

export const totalText = (recordings) => joinWholeFacts([
  countText(recordings.length, 'recording'),
  sizeText(recordings.reduce((sum, {size}) => sum + (size || 0), 0))])

export const deleteQuestion = ({recordings, keepsDeleted, picked}) => {
  const count = countText(recordings.length, 'recording')
  const names = namesOf(recordings, picked)
  if (keepsDeleted) {
    return {title: picked ? `Move ${count} to Deleted?` : 'Move to Deleted?',
      body: `${names}. You can restore ${recordings.length === 1 ? 'it' : 'them'} from Deleted.`,
      action: 'Move to Deleted', undoable: true}
  }
  return {title: picked ? `Delete ${count}?` : 'Delete this recording?',
    body: `${names}. ${FOR_GOOD}`, action: 'Delete'}
}

export const deleteNowQuestion = ({recordings, picked}) => ({
  title: picked ? `Delete ${countText(recordings.length, 'recording')} now?` : 'Delete now?',
  body: `${namesOf(recordings, picked)}. ${FOR_GOOD}`, action: 'Delete now'})

export const emptyQuestion = (recordings) => ({title: 'Empty Deleted?',
  body: `${totalText(recordings)}. ${FOR_GOOD}`, action: 'Empty Deleted'})

export const partlyDone = ({done, total, message}) => done
  ? `${done} of ${countText(total, 'recording')} changed. ${message}`
  : message

const running = {asking: false, changing: false}

export const askToDelete = async ({recordings, picked = false, onDone}) => {
  if (running.asking || running.changing) return
  running.asking = true
  await readKeepDeleted().catch(() => {})
  running.asking = false
  const {keepsDeleted} = recordingsStore
  askToConfirm({...deleteQuestion({recordings, keepsDeleted, picked}), onConfirm: () =>
    change({recordings, act: deleteRecordings, onDone, text: (done) => goneText({done, picked})})})
}

export const goneText = ({done, picked}) => {
  const deleted = done.filter((answer) => answer === 'deleted').length
  const moved = done.length - deleted
  if (!deleted) return movedText(moved, picked)
  if (!moved) return deletedText(deleted, picked)
  return `${movedText(moved, true)}. ${deletedText(deleted, true)}`
}

export const askToDeleteNow = ({recordings, picked = false, onDone}) =>
  askToConfirm({...deleteNowQuestion({recordings, picked}), onConfirm: () =>
    change({recordings, act: deleteRecordingsNow, onDone, text: deletedText(recordings.length, picked)})})

export const askToEmptyDeleted = (recordings) =>
  askToConfirm({...emptyQuestion(recordings), onConfirm: () =>
    change({recordings, act: deleteRecordingsNow, text: 'Deleted is empty'})})

export const restore = ({recordings, picked = false, onDone}) =>
  change({recordings, act: restoreRecordings, onDone,
    text: picked ? `${countText(recordings.length, 'recording')} restored` : 'Restored'})

export const protect = ({recordings, onDone}) =>
  change({recordings, act: protectRecordings, onDone,
    text: `${countText(recordings.length, 'recording')} protected`})

const change = async ({recordings, act, text, onDone}) => {
  if (running.changing) return
  running.changing = true
  try {
    const done = await act(recordings)
    toast(typeof text === 'function' ? text(done) : text)
  } catch (error) {
    toast(partlyDone({done: error.done, total: recordings.length, message: error.message}))
  } finally {
    running.changing = false
  }
  onDone?.()
}

const movedText = (count, picked) => picked
  ? `${countText(count, 'recording')} moved to Deleted`
  : 'Moved to Deleted'

const deletedText = (count, picked) => picked
  ? `${countText(count, 'recording')} deleted`
  : 'Recording deleted'

const namesOf = (recordings, picked) => picked && recordings.length > 1
  ? namesText(recordings.map(({title}) => title || 'Untitled'))
  : `${recordings[0].title}, ${episodeName(recordings[0])}`
