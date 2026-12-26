import {computed, onMounted, ref, watch} from '/vendor/vue.runtime.esm-browser.prod.js'
import {toast} from '../dom.js'
import {nextAiringText} from '../format.js'
import {findNextAiring, nextAirings, recordNextAiring} from '../stores/next-airings.js'
import {scheduledStore} from '../stores/scheduled.js'

export const DamagedMark = {
  template: `<span class="damaged-mark"><svg viewBox="0 0 18 18" aria-hidden="true">
    <path d="M9 3.75L14.65 13.6H3.35z" /><path class="stem" d="M9 6.6v4M9 13.3v0" /></svg>Damaged</span>`,
}

export const NextAiringButton = {
  props: {recording: {type: Object, required: true}},
  template: `
    <button v-if="airing" class="button quiet next-airing" type="button" :disabled="busy"
      @click="record">{{ label }}</button>
  `,
  setup(props) {
    const busy = ref(false)
    const airing = computed(() => props.recording.damaged && nextAirings[props.recording.uuid])
    const label = computed(() => nextAiringText(airing.value.start, scheduledStore.clock))
    const find = () => { if (props.recording.damaged) findNextAiring(props.recording.uuid) }
    const record = async () => {
      busy.value = true
      try {
        await recordNextAiring(props.recording.uuid)
        toast('Recording scheduled')
      } catch (error) {
        toast(error.message)
      }
      busy.value = false
    }
    onMounted(find)
    watch(() => props.recording.uuid, find)
    return {airing, busy, label, record}
  },
}
