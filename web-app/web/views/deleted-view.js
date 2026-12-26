import {computed, createApp} from '/vendor/vue.runtime.esm-browser.prod.js'
import {deletedText, episodeName, joinWholeFacts, sizeText} from '../format.js'
import {askToDeleteNow, askToEmptyDeleted, restore, totalText} from '../recording-changes.js'
import {recordingsStore} from '../stores/recordings.js'
import {RestoreIcon, TrashIcon} from './icons.js'
import {FactsLine} from './facts.js'
import {SelectableRecording, SelectionBar, SelectionHead, useSelection} from './selection.js'

export const mountDeletedView = (target) => createApp(DeletedView).mount(target)

const factsOf = (recording) => joinWholeFacts([deletedText(recording.deleted_at),
  recording.channel, sizeText(recording.size)])

const DeletedRow = {
  components: {FactsLine, RestoreIcon, TrashIcon},
  props: {recording: {type: Object, required: true}},
  template: `
    <section class="card show single">
      <h2>{{ recording.title }}</h2>
      <div class="episode">
        <div class="episode-text">
          <p class="episode-name">{{ name }}</p>
          <p class="detail"><facts-line :text="facts" /></p>
        </div>
        <div class="episode-actions">
          <button class="icon-button" type="button" :aria-label="'Restore ' + spoken"
            @click="putBack"><restore-icon /></button>
          <button class="icon-button" type="button" :aria-label="'Delete ' + spoken + ' now'"
            @click="deleteNow"><trash-icon /></button>
        </div>
      </div>
    </section>
  `,
  setup(props) {
    const name = computed(() => episodeName(props.recording))
    const spoken = computed(() => `${props.recording.title}, ${name.value}`)
    return {name, spoken, facts: computed(() => factsOf(props.recording)),
      putBack: () => restore({recordings: [props.recording]}),
      deleteNow: () => askToDeleteNow({recordings: [props.recording]})}
  },
}

const DeletedView = {
  components: {DeletedRow, SelectableRecording, SelectionBar, SelectionHead},
  template: `
    <div v-if="store.deletedLoaded" :class="{selecting: selection.active.value}">
      <p v-if="!store.deleted.length" class="empty">Deleted is empty.</p>
      <template v-else-if="selection.active.value">
        <selection-head :selection="selection" />
        <div class="list">
          <selectable-recording v-for="recording in store.deleted" :key="recording.uuid"
            :recording="recording" :facts="factsOf(recording)" :selection="selection" />
        </div>
        <selection-bar :selection="selection" :actions="actions" />
      </template>
      <template v-else>
        <div class="list-head">
          <p class="summary">{{ total }}</p>
          <button class="button quiet head-button" type="button"
            @click="selection.start">Select</button>
        </div>
        <div class="deleted-actions">
          <button class="button quiet" type="button" @click="restoreAll">Restore all</button>
          <button class="button danger" type="button" @click="empty">Empty Deleted</button>
        </div>
        <div class="list">
          <deleted-row v-for="recording in store.deleted" :key="recording.uuid"
            :recording="recording" />
        </div>
      </template>
    </div>
  `,
  setup() {
    const store = recordingsStore
    const selection = useSelection(() => store.deleted)
    const all = () => [...store.deleted]
    const chosen = () => ({recordings: selection.recordings.value, picked: true,
      onDone: selection.stop})
    const actions = [
      {label: 'Restore', run: () => {
        selection.busy.value = true
        restore(chosen())
      }},
      {label: 'Delete now', danger: true, run: () => askToDeleteNow(chosen())},
    ]
    return {store, selection, actions, factsOf, total: computed(() => totalText(store.deleted)),
      restoreAll: () => restore({recordings: all(), picked: true}),
      empty: () => askToEmptyDeleted(all())}
  },
}
