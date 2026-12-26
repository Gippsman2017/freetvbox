import {computed, createApp, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {dayText, timeText} from '../format.js'
import {onNowStore, refreshOnNow} from '../stores/on-now.js'
import {refreshScheduled, scheduledStore} from '../stores/scheduled.js'
import {OnNowList} from './on-now-view.js'

const SIDE_TABS = [['tv', 'Live TV'], ['radio', 'Live radio']]

export const mountRemoteSide = (target) => createApp(RemoteSide).mount(target)

export const refreshRemoteSide = () => Promise.all([refreshOnNow(), refreshScheduled()])

const RemoteSide = {
  components: {OnNowList},
  template: `
    <template v-if="shown">
      <p v-if="recordingNow.length" class="side-strip live"><span class="mark"
        aria-hidden="true"></span>{{ recordingText }}</p>
      <p v-else class="side-strip">{{ nextText }}</p>
      <h2 class="side-title">On now</h2>
      <div class="segments side-tabs" role="group" aria-label="On now">
        <button v-for="[key, label] in tabs" :key="key" class="side-tab" type="button"
          :aria-pressed="String(tab === key)" @click="tab = key">{{ label }}</button>
      </div>
      <on-now-list :key="tab" :kind="tab" />
    </template>
  `,
  setup() {
    const tab = ref('tv')
    const shown = computed(() => Boolean(onNowStore.guide && scheduledStore.loaded))
    const recordingNow = computed(() =>
      scheduledStore.recordings.filter((recording) => recording.recording))
    const recordingText = computed(() =>
      `Recording ${recordingNow.value.map((recording) => recording.title).join(', ')}`)
    const nextText = computed(() => {
      const next = scheduledStore.recordings
        .filter((recording) => !recording.recording && !recording.clash_skipped)
        .sort((a, b) => a.start - b.start)[0]
      if (!next) return 'Nothing scheduled'
      return `Next recording: ${next.title}, ${dayText(next.start)} ` +
        timeText(next.start, onNowStore.guide.clock)
    })
    return {tab, tabs: SIDE_TABS, shown, recordingNow, recordingText, nextText}
  },
}
