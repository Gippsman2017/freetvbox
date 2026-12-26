import {computed, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {toast} from '../dom.js'
import {episodeName} from '../format.js'
import {playOnTv} from '../on-tv.js'
import {protectLabel, protectedToast} from '../protect.js'
import {BLOCKED_DOWNLOAD, downloadAllowed} from '../recording-actions.js'
import {askToDelete} from '../recording-changes.js'
import {setProtected} from '../stores/recordings.js'
import {DownloadIcon, LockIcon, PlayIcon, TrashIcon} from './icons.js'

export const RecordingButtons = {
  components: {DownloadIcon, LockIcon, PlayIcon, TrashIcon},
  props: {recording: {type: Object, required: true}},
  template: `
    <button class="icon-button" type="button" :aria-label="'Play ' + name + ' on the TV'"
      :disabled="playing" @click="play"><play-icon /></button>
    <button :class="['icon-button', 'protect', {on: recording.protected}]" type="button"
      :aria-pressed="String(Boolean(recording.protected))" :aria-label="lockLabel"
      @click="toggleLock"><lock-icon /></button>
    <a class="icon-button" :href="'/media/recordings/' + recording.uuid + '.ts'" download=""
      :aria-label="'Download ' + name" @click="download"><download-icon /></a>
    <button class="icon-button" type="button" :aria-label="'Delete ' + name"
      @click="confirmDelete"><trash-icon /></button>
  `,
  setup(props) {
    const playing = ref(false)
    const name = computed(() => `${props.recording.title}, ${episodeName(props.recording)}`)
    const lockLabel = computed(() => protectLabel({recording: props.recording, name: name.value}))
    const play = async () => {
      playing.value = true
      await playOnTv({recording: props.recording.uuid, name: props.recording.title})
      playing.value = false
    }
    const toggleLock = async () => {
      const protectedNow = !props.recording.protected
      try {
        await setProtected(props.recording, protectedNow)
        toast(protectedToast(protectedNow))
      } catch (error) {
        toast(error.message)
      }
    }
    const download = async (event) => {
      const link = event.currentTarget
      if (link.dataset.checked) return delete link.dataset.checked
      event.preventDefault()
      if (!await downloadAllowed(props.recording.uuid)) return toast(BLOCKED_DOWNLOAD)
      link.dataset.checked = 'yes'
      link.click()
    }
    const confirmDelete = () => askToDelete({recordings: [props.recording]})
    return {playing, name, lockLabel, play, toggleLock, download, confirmDelete}
  },
}
