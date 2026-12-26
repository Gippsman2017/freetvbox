import {computed, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {episodeName} from '../format.js'
import {FactsLine} from './facts.js'
import {CheckIcon} from './icons.js'

export const useSelection = (listed) => {
  const active = ref(false)
  const busy = ref(false)
  const chosen = ref(new Set())
  const recordings = computed(() => listed().filter(({uuid}) => chosen.value.has(uuid)))
  const choose = (uuids) => { chosen.value = new Set(uuids) }
  const start = () => {
    choose([])
    active.value = true
  }
  const stop = () => {
    choose([])
    active.value = false
    busy.value = false
  }
  const toggle = (uuid) => {
    const others = [...chosen.value].filter((id) => id !== uuid)
    choose(others.length === chosen.value.size ? [...others, uuid] : others)
  }
  const chooseAll = () => choose(listed().map(({uuid}) => uuid))
  const summary = computed(() => `${recordings.value.length} of ${listed().length} selected`)
  return {active, busy, chosen, recordings, summary, start, stop, toggle, chooseAll}
}

export const SelectionHead = {
  props: {selection: {type: Object, required: true}},
  template: `
    <div class="list-head">
      <p class="summary" role="status">{{ selection.summary.value }}</p>
      <div class="list-head-buttons">
        <button class="button quiet head-button" type="button"
          @click="selection.chooseAll">Select all</button>
        <button class="button quiet head-button" type="button"
          @click="selection.stop">Done</button>
      </div>
    </div>
  `,
}

export const SelectableRecording = {
  components: {CheckIcon, FactsLine},
  props: {recording: {type: Object, required: true}, facts: String,
    selection: {type: Object, required: true}},
  template: `
    <label :class="['card', 'show', 'single', 'selectable', {chosen: on}]">
      <input class="visually-hidden" type="checkbox" :checked="on"
        @change="selection.toggle(recording.uuid)">
      <span class="select-mark" aria-hidden="true"><check-icon v-if="on" /></span>
      <span class="episode-text">
        <span class="show-title">{{ recording.title }}</span>
        <span class="episode-name">{{ name }}</span>
        <span class="detail"><facts-line :text="facts" :damaged="marked" /></span>
      </span>
    </label>
  `,
  setup(props) {
    const on = computed(() => props.selection.chosen.value.has(props.recording.uuid))
    const marked = computed(() => Boolean(props.recording.damaged && !props.recording.deleted_at))
    return {on, marked, name: computed(() => episodeName(props.recording))}
  },
}

export const SelectionBar = {
  props: {selection: {type: Object, required: true}, actions: {type: Array, required: true}},
  template: `
    <div class="selection-bar">
      <button v-for="action in actions" :key="action.label" type="button"
        :class="['button', action.danger ? 'danger' : 'quiet']"
        :disabled="selection.busy.value || !selection.recordings.value.length"
        @click="action.run">{{ action.label }}</button>
    </div>
  `,
}
