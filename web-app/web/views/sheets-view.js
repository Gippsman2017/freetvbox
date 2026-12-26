import {computed, createApp} from '/vendor/vue.runtime.esm-browser.prod.js'
import {$} from '../dom.js'
import {joinFacts} from '../format.js'
import {TOO_MANY_MATCHES, addWatchWords, channelChoices, chooseSheetAction, guidePadding,
  keepChoices, markText, optionsSheet, paddingChoices, pendingText, playFromSheet, playLabel, programmeSheet, ruleChannel,
  runExtraTimeAction, saveOptions, sheetActions, sheetAiring, sheetChannelName, showSheetInfo,
  skipRecordedChoices, tooManyMatches, watchWordsChoices, watchWordsProgrammes, watchWordsTime}
  from '../guide.js'
import {recordingsStore} from '../stores/recordings.js'
import {FactsLine} from './facts.js'
import {RecordByTimeSheet} from './record-by-time-view.js'

export const mountSheets = () => {
  createApp(ProgrammeSheet).mount($('programme-content'))
  createApp(OptionsSheet).mount($('series-options-content'))
}

const seriesFacts = (rule) => joinFacts([rule.watch ? 'Watchlist' : 'Series',
  ruleChannel(rule)])

const ChoiceField = {
  props: {id: String, label: String, choices: Array, values: Object, name: String,
    number: Boolean, toggle: Boolean},
  template: `
    <label class="field-label" :for="id">{{ label }}</label>
    <select class="select" :id="id" :value="String(values[name])" @change="pick($event.target)">
      <option v-for="[choice, text] in choices" :key="String(choice)"
        :value="String(choice)">{{ text }}</option>
    </select>
  `,
  setup(props) {
    const pick = (field) => {
      const {name, number, toggle, values} = props
      if (toggle) values[name] = field.value === 'true'
      else values[name] = number ? Number(field.value) : field.value
    }
    return {pick}
  },
}

const PaddingFields = {
  components: {ChoiceField},
  props: {values: {type: Object, required: true}, started: Boolean},
  template: `
    <div class="padding-fields">
      <div v-if="!started" class="padding-field">
        <choice-field id="padding-start_early" label="Start early" name="start_early" number
          :values="values" :choices="paddingChoices('start_early', values.start_early)" />
      </div>
      <div class="padding-field">
        <choice-field id="padding-finish_late" label="Finish late" name="finish_late" number
          :values="values" :choices="paddingChoices('finish_late', values.finish_late)" />
      </div>
    </div>
  `,
  setup: () => ({paddingChoices}),
}

const ProgrammeSheet = {
  components: {FactsLine, PaddingFields},
  template: `
    <template v-if="event && sheet.mode === 'extra'">
      <h2 id="programme-title">Extra time</h2>
      <p class="detail">{{ event.title }}</p>
      <padding-fields :values="padding" :started="started" />
      <div class="sheet-actions">
        <button class="button primary" type="button" :disabled="Boolean(sheet.pending)"
          @click="runExtraTimeAction">{{ sheet.pending ? pendingText({kind: sheet.pending})
          : sheet.label }}</button>
        <button class="button quiet" type="button" :disabled="Boolean(sheet.pending)"
          @click="showSheetInfo">Back</button>
      </div>
    </template>
    <template v-else-if="event">
      <h2 id="programme-title">{{ event.title }}</h2>
      <p v-if="event.episode" class="sheet-episode">{{ event.episode }}</p>
      <p class="detail"><facts-line :text="airing" /></p>
      <p v-if="!aired && event.mark" class="sheet-status"><span :class="['mark', event.mark]"
        aria-hidden="true"></span>{{ markText(event) }}</p>
      <p v-if="event.subtitle">{{ event.subtitle }}</p>
      <p v-if="synopsis" class="detail">{{ synopsis }}</p>
      <p v-if="aired" class="sheet-status">This programme has already aired.</p>
      <div class="sheet-actions">
        <button v-if="playable" class="button primary on-tv" type="button"
          :disabled="sheet.pending === 'play'" @click="playFromSheet(event)">{{
          playLabel() }}</button>
        <button v-for="action in actions" :key="action.label" :class="['button', action.style]"
          type="button" :disabled="Boolean(sheet.pending)"
          @click="chooseSheetAction(event, action)">{{ sheet.pending === action.kind
          ? pendingText(action) : action.label }}</button>
      </div>
    </template>
  `,
  setup() {
    const sheet = programmeSheet
    const event = computed(() => sheet.event)
    const now = () => Math.floor(Date.now() / 1000)
    const aired = computed(() => event.value.stop <= now())
    const started = computed(() => event.value.start <= now())
    const playable = computed(() => event.value.start <= now() && now() < event.value.stop &&
      Boolean(sheetChannelName(event.value)))
    const airing = computed(() => sheetAiring(event.value))
    const synopsis = computed(() => {
      const {description, subtitle} = event.value
      return description && description !== subtitle ? description : ''
    })
    const actions = computed(() => sheetActions(event.value))
    return {sheet, event, aired, started, playable, airing, synopsis, actions,
      padding: computed(guidePadding), markText, pendingText, playLabel, playFromSheet,
      chooseSheetAction, runExtraTimeAction, showSheetInfo}
  },
}

const OptionsSheet = {
  components: {ChoiceField, FactsLine, PaddingFields, RecordByTimeSheet},
  template: `
    <record-by-time-sheet v-if="sheet.kind === 'by-time'" />
    <template v-else-if="sheet.kind === 'extra' && sheet.recording">
      <h2 id="series-options-title">Extra time</h2>
      <p class="detail">{{ sheet.recording.title }}</p>
      <padding-fields :values="sheet.values" :started="Boolean(sheet.recording.recording)" />
    </template>
    <template v-else-if="sheet.kind === 'series' && sheet.rule">
      <h2 id="series-options-title">{{ sheet.rule.title || 'Series recording' }}</h2>
      <p class="detail"><facts-line :text="seriesFacts(sheet.rule)" /></p>
      <padding-fields :values="sheet.values" />
      <div class="padding-field keep-field">
        <choice-field id="series-keep" label="Episodes to keep" name="keep" number
          :values="sheet.values" :choices="keepChoices(sheet.values.keep)" />
        <p class="detail">{{ library.keepsDeleted ? 'Older episodes move to Deleted' :
          'Older episodes are deleted' }} when a new one finishes. Partly watched episodes are kept.</p>
      </div>
      <div class="padding-field keep-field">
        <choice-field id="series-skip-recorded" label="Skip episodes already recorded"
          name="skip_recorded" toggle :values="sheet.values" :choices="skipRecordedChoices()" />
      </div>
      <div v-if="sheet.rule.watch" class="padding-field keep-field">
        <choice-field id="series-channels" label="Channels" name="channels"
          :values="sheet.values" :choices="channelChoices()" />
      </div>
    </template>
    <template v-else-if="sheet.kind === 'words' && sheet.preview">
      <h2 id="series-options-title">Add “{{ sheet.preview.words }}” to the Watchlist</h2>
      <div class="padding-field keep-field">
        <choice-field id="watch-words-scope" label="Coming up in the next 7 days"
          name="descriptions" toggle :values="sheet.values"
          :choices="watchWordsChoices(sheet.preview)" />
      </div>
      <div class="watch-words-list">
        <div v-for="programme in watchWordsProgrammes(sheet.preview, sheet.values.descriptions)"
          :key="programme.id" class="episode">
          <div class="episode-text">
            <p class="episode-name">{{ programme.title }}</p>
            <p class="detail"><facts-line
              :text="watchWordsTime(programme) + ' · ' + programme.channel" /></p>
            <p v-if="!programme.in_title" class="detail">Word in the description</p>
          </div>
        </div>
      </div>
      <p v-if="tooManyMatches(sheet.preview, sheet.values.descriptions)"
        class="detail watch-words-limit" role="status">{{ tooManyText }}</p>
      <div class="sheet-actions">
        <button class="button primary" type="button"
          :disabled="sheet.saving || tooManyMatches(sheet.preview, sheet.values.descriptions)"
          @click="addWatchWords">Add to the Watchlist</button>
      </div>
    </template>
    <div v-if="['extra', 'series'].includes(sheet.kind)" class="sheet-actions">
      <button class="button primary" type="button" :disabled="sheet.saving"
        @click="saveOptions">Save</button>
    </div>
  `,
  setup: () => ({sheet: optionsSheet, library: recordingsStore, seriesFacts, keepChoices, channelChoices,
    skipRecordedChoices, saveOptions, addWatchWords, watchWordsChoices, watchWordsProgrammes,
    watchWordsTime, tooManyMatches, tooManyText: TOO_MANY_MATCHES}),
}
