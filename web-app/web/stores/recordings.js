import {reactive, watchEffect} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api} from '../dom.js'

const NOT_FOUND = 404

export const recordingsStore = reactive({recordings: [], loaded: false, deleted: [],
  deletedLoaded: false, keepsDeleted: false})

export const refreshRecordings = async () => {
  const {recordings} = await api('GET', 'recordings')
  recordingsStore.recordings = recordings
  recordingsStore.loaded = true
}

export const refreshDeleted = async () => {
  const {recordings} = await api('GET', 'recordings/deleted')
  recordingsStore.deleted = [...recordings].sort((a, b) => b.deleted_at - a.deleted_at)
  recordingsStore.deletedLoaded = true
}

export const readKeepDeleted = async () => {
  try {
    const {keep_deleted_recordings: keeps} = await api('GET', 'settings')
    recordingsStore.keepsDeleted = keeps !== false
  } catch (error) {
    recordingsStore.keepsDeleted = false
    if (error.status === 401) throw error
  }
}

export const setProtected = async (recording, protectedNow) => {
  const shown = recordingOf(recording.uuid)
  if (shown) shown.protected = protectedNow
  try {
    await api('PATCH', `recordings/${recording.uuid}`, {protected: protectedNow})
  } catch (error) {
    if (shown) shown.protected = !protectedNow
    if (error.status === NOT_FOUND) refreshQuietly()
    throw error
  }
  refreshQuietly()
}

export const protectRecordings = (recordings) => oneAtATime(recordings, (recording) =>
  api('PATCH', `recordings/${recording.uuid}`, {protected: true}))

export const deleteRecordings = (recordings) => oneAtATime(recordings, async (recording) => {
  const {deleted} = await api('DELETE', `recordings/${recording.uuid}`)
  leaveList('recordings', recording)
  return deleted ? 'deleted' : 'moved'
})

export const restoreRecordings = (recordings) => oneAtATime(recordings, async (recording) => {
  await api('POST', `recordings/${recording.uuid}/restore`)
  leaveList('deleted', recording)
})

export const deleteRecordingsNow = (recordings) => oneAtATime(recordings, async (recording) => {
  await api('DELETE', `recordings/deleted/${recording.uuid}`)
  leaveList('deleted', recording)
})

const oneAtATime = async (recordings, change) => {
  const done = []
  let gone = null
  try {
    for (const recording of recordings) {
      try {
        done.push(await change(recording))
      } catch (error) {
        if (error.status !== NOT_FOUND) throw error
        gone = error
      }
    }
    if (gone) throw gone
  } catch (error) {
    throw Object.assign(error, {done: done.length})
  } finally {
    refreshQuietly()
  }
  return done
}

const leaveList = (list, recording) => {
  recordingsStore[list] = recordingsStore[list].filter(({uuid}) => uuid !== recording.uuid)
}

const refreshQuietly = () => Promise.all([refreshRecordings(), refreshDeleted()]).catch(() => {})

const recordingOf = (uuid) => recordingsStore.recordings.find((recording) =>
  recording.uuid === uuid)

watchEffect(() => {
  const count = recordingsStore.deleted.length
  for (const label of document.querySelectorAll('.deleted-count')) {
    label.textContent = count || ''
  }
  for (const link of document.querySelectorAll('.deleted-segment')) {
    link.hidden = !count && !link.closest('#view-deleted')
  }
})
