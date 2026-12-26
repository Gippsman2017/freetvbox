import {computed, createApp, onUnmounted, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {countText, dayText, durationText, episodeName, groupByShow, joinWholeFacts, sizeText}
  from '../format.js'
import {askToDelete, protect, totalText} from '../recording-changes.js'
import {DEFAULT_SORT, RECORDING_COLUMNS, nextSort, sortedRecordingRows, validSort}
  from '../table-sort.js'
import {DESKTOP} from '../desktop.js'
import {recordingsStore} from '../stores/recordings.js'
import {DamagedMark, NextAiringButton} from './damaged.js'
import {FactsLine} from './facts.js'
import {RecordingButtons} from './recording-buttons.js'
import {SortArrow} from './icons.js'
import {SelectableRecording, SelectionBar, SelectionHead, useSelection} from './selection.js'

const SORT_KEY = 'freetvbox.recordingsSort'

export const mountRecordingsView = (target) => createApp(RecordingsView).mount(target)

const dayUnlessNamed = (recording) => {
  const day = dayText(recording.start)
  return episodeName(recording) === day ? '' : day
}

const factsOf = (recording) => joinWholeFacts([recording.channel, dayUnlessNamed(recording),
  durationText(recording.duration), sizeText(recording.size)])

const EpisodeRow = {
  components: {FactsLine, NextAiringButton, RecordingButtons},
  props: {recording: {type: Object, required: true}},
  template: `
    <div class="episode">
      <div class="episode-text">
        <p class="episode-name">{{ name }}</p>
        <p class="detail"><facts-line :text="facts" :damaged="recording.damaged" /></p>
      </div>
      <div class="episode-actions"><recording-buttons :recording="recording" /></div>
      <next-airing-button :recording="recording" />
    </div>
  `,
  setup(props) {
    const name = computed(() => episodeName(props.recording))
    return {name, facts: computed(() => factsOf(props.recording))}
  },
}

const RecordingTable = {
  components: {DamagedMark, NextAiringButton, RecordingButtons, SortArrow},
  props: {recordings: {type: Array, required: true}},
  template: `
    <div class="recording-table" id="recordings-table" role="table" aria-label="Recordings">
      <div class="recording-row head" role="row">
        <span v-for="column in columns" :key="column.key"
          :class="['sort-head', {'number-head': column.number}]" role="columnheader"
          :aria-sort="sort.key === column.key ? order : 'none'">
          <button class="sort-button" type="button" :data-sort="column.key"
            @click="choose(column.key)">{{ column.label }}<sort-arrow
              v-if="sort.key === column.key" :descending="sort.descending" /></button>
        </span>
        <span role="columnheader"><span class="visually-hidden">Actions</span></span>
      </div>
      <div v-for="row in rows" :key="row.recording.uuid"
        :class="['recording-row', {first: row.showTitle}]" role="row">
        <span class="recording-show" role="cell">{{ row.recording.title }}</span>
        <span :class="['recording-episode', {damaged: row.recording.damaged}]" role="cell">{{
          episodeName(row.recording) }}<template v-if="row.recording.damaged"><damaged-mark
          /><next-airing-button :recording="row.recording" /></template></span>
        <span class="recording-fact" role="cell">{{ row.recording.channel || '' }}</span>
        <span class="recording-fact" role="cell">{{ dayText(row.recording.start) }}</span>
        <span class="recording-fact number" role="cell">{{
          durationText(row.recording.duration) }}</span>
        <span class="recording-fact number" role="cell">{{ sizeText(row.recording.size) }}</span>
        <span class="recording-actions" role="cell">
          <recording-buttons :recording="row.recording" />
        </span>
      </div>
    </div>
  `,
  setup(props) {
    const sort = ref(readSort())
    const order = computed(() => (sort.value.descending ? 'descending' : 'ascending'))
    const rows = computed(() => sortedRecordingRows(props.recordings, sort.value))
    const choose = (key) => {
      sort.value = nextSort(sort.value, key)
      writeSort(sort.value)
    }
    return {columns: RECORDING_COLUMNS, sort, order, rows, choose, episodeName, dayText,
      durationText, sizeText}
  },
}

const RecordingsView = {
  components: {EpisodeRow, FactsLine, RecordingTable, SelectableRecording, SelectionBar, SelectionHead},
  template: `
    <div v-if="selection.active.value" class="selecting">
      <selection-head :selection="selection" />
      <div class="list">
        <selectable-recording v-for="recording in newestFirst" :key="recording.uuid"
          :recording="recording" :facts="factsOf(recording)" :selection="selection" />
      </div>
      <selection-bar :selection="selection" :actions="actions" />
    </div>
    <div v-else-if="summary" class="list-head">
      <p class="summary recordings-summary" id="recordings-summary">{{ summary }}</p>
      <button class="button quiet head-button" type="button"
        @click="selection.start">Select</button>
    </div>
    <div v-if="showList" class="list" id="recordings-list">
      <div v-if="!store.recordings.length" class="empty">
        <p>No recordings yet.</p>
        <a class="button primary" href="#guide">Open the Guide</a>
      </div>
      <template v-for="group in groups" :key="group.title">
        <section v-if="group.recordings.length === 1" class="card show single">
          <h2>{{ group.title }}</h2>
          <episode-row :recording="group.recordings[0]" />
        </section>
        <details v-else class="card show">
          <summary>
            <span class="show-title">{{ group.title }}</span>
            <span class="detail"><facts-line :text="groupFacts(group)" /></span>
          </summary>
          <episode-row v-for="recording in group.recordings" :key="recording.uuid"
            :recording="recording" />
        </details>
      </template>
    </div>
    <recording-table v-if="showTable" :recordings="store.recordings" />
  `,
  setup() {
    const store = recordingsStore
    const desktop = useMatchMedia(DESKTOP)
    const selection = useSelection(() => store.recordings)
    const newestFirst = computed(() => [...store.recordings].sort((a, b) => b.start - a.start))
    const summary = computed(() => (store.recordings.length ? totalText(store.recordings) : ''))
    const shown = computed(() => store.loaded && !selection.active.value)
    const showList = computed(() => shown.value && (!desktop.value || !store.recordings.length))
    const showTable = computed(() => shown.value && desktop.value && store.recordings.length > 0)
    const chosen = () => ({recordings: selection.recordings.value, picked: true,
      onDone: selection.stop})
    const actions = [
      {label: 'Protect', run: () => {
        selection.busy.value = true
        protect(chosen())
      }},
      {label: 'Delete', danger: true, run: () => askToDelete(chosen())},
    ]
    const groups = computed(() => groupByShow(store.recordings))
    const groupFacts = (group) =>
      joinWholeFacts([countText(group.recordings.length, 'episode'), sizeText(group.bytes)])
    return {store, selection, newestFirst, actions, factsOf, summary, showList, showTable, groups, groupFacts}
  },
}

const useMatchMedia = (query) => {
  const list = matchMedia(query)
  const matches = ref(list.matches)
  const follow = () => { matches.value = list.matches }
  list.addEventListener('change', follow)
  onUnmounted(() => list.removeEventListener('change', follow))
  return matches
}

const readSort = () => {
  try {
    return validSort(JSON.parse(localStorage.getItem(SORT_KEY)))
  } catch {
    return DEFAULT_SORT
  }
}

const writeSort = (sort) => {
  try {
    localStorage.setItem(SORT_KEY, JSON.stringify(sort))
  } catch {}
}
