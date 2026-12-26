import {computed, createApp, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, askToConfirm, toast} from '../dom.js'
import {KEEP_DEFAULT, clashSizeText, dayStart, durationText, guideDayText, joinFacts, keepText,
  moveChoices, paddingSummary, skippedNetworksText, spanText, timeText, weekdayText}
  from '../format.js'
import {CHANNEL_GROUPS, DONE, WATCH_TITLE_LIMIT, confirmScheduledCancel, loadScheduled,
  openScheduledExtraTime, openSeriesOptions, openWatchWords, refreshAfterChange,
  refreshAfterRefusal} from '../guide.js'
import {openRecordByTime} from '../record-by-time.js'
import {scheduledStore, waitingCount} from '../stores/scheduled.js'
import {FactsLine} from './facts.js'

const HOUR = 60 * 60
const WEEK_DAYS = 7
const GROUP_ORDER = ['Recording now', 'Today', 'Tomorrow', 'Later this week', 'Later']

export const mountScheduledView = (target) => createApp(ScheduledView).mount(target)

const ScheduledRow = {
  components: {FactsLine},
  props: {recording: {type: Object, required: true}, withDay: Boolean, now: Number},
  template: `
    <div :class="['episode', 'scheduled-row', {wrapping: hasExtraTime}]">
      <span class="scheduled-time">{{ time }}</span>
      <div class="episode-text">
        <p class="episode-name">{{ recording.title }}</p>
        <p class="detail"><facts-line :text="facts" /></p>
        <p v-if="padding" class="detail">{{ padding }}</p>
        <p v-if="recording.clash_skipped" class="detail clash-mark">Skipped for a clash</p>
        <span v-if="recording.recording && airing" class="progress" aria-hidden="true"><span
          :style="{width: share + '%'}"></span></span>
      </div>
      <span v-if="recording.recording" class="rec-badge">REC</span>
      <div v-if="recording.recording && hasExtraTime" class="row-buttons">
        <button class="small-button" type="button"
          :aria-label="'Extra time for ' + recording.title" @click="extraTime">Extra time</button>
      </div>
      <div v-if="!recording.recording && canCancel" class="row-buttons">
        <button v-if="hasExtraTime" class="small-button" type="button"
          :aria-label="'Extra time for ' + recording.title" @click="extraTime">Extra time</button>
        <button class="small-button" type="button"
          :aria-label="cancelLabel + ' ' + recording.title"
          @click="cancel">{{ cancelLabel }}</button>
      </div>
    </div>
  `,
  setup(props) {
    const time = computed(() => [props.withDay && weekdayText(props.recording.start),
      timeText(props.recording.start, scheduledStore.clock)].filter(Boolean).join(' '))
    const facts = computed(() => joinFacts([props.recording.channel,
      durationText(props.recording.stop - props.recording.start),
      props.recording.series && 'Series']))
    const padding = computed(() =>
      paddingSummary(props.recording.start_early, props.recording.finish_late) ||
      (props.recording.by_time ? 'By time' : ''))
    const hasExtraTime = computed(() => !props.recording.series && !props.recording.clash_skipped)
    const canCancel = computed(() => !props.recording.series || !props.recording.clash_skipped)
    const airing = computed(() => props.recording.start <= props.now
      && props.now < props.recording.stop)
    const share = computed(() => Math.round((props.now - props.recording.start) /
      (props.recording.stop - props.recording.start) * 100))
    const cancelLabel = computed(() => (props.recording.series ? 'Skip' : 'Cancel'))
    const extraTime = () => openScheduledExtraTime(props.recording)
    const cancel = () => confirmScheduledCancel(props.recording)
    return {time, facts, padding, hasExtraTime, canCancel, airing, share, cancelLabel, extraTime, cancel}
  },
}

const SeriesRow = {
  components: {FactsLine},
  props: {rule: {type: Object, required: true}},
  template: `
    <div :class="['episode', 'series-row', {paused: rule.paused}]">
      <div class="episode-text">
        <p class="episode-name">{{ title }}</p>
        <p class="detail"><facts-line :text="facts" /></p>
        <p class="detail"><facts-line :text="rules" /></p>
      </div>
      <div class="row-buttons">
        <button class="small-button" type="button" :disabled="pausing"
          :aria-label="pauseLabel + ' series ' + title"
          @click="togglePause">{{ pauseLabel }}</button>
        <button class="small-button" type="button" :aria-label="'Options for ' + title"
          @click="options">Options</button>
        <button class="small-button" type="button" :aria-label="'Cancel series ' + title"
          @click="cancel">Cancel series</button>
      </div>
    </div>
  `,
  setup(props) {
    const pausing = ref(false)
    const title = computed(() => props.rule.title || 'Series recording')
    const coming = computed(() => {
      if (props.rule.paused) return 'Paused'
      return props.rule.upcoming ? `${props.rule.upcoming} coming up` : 'Not in the Guide yet'
    })
    const facts = computed(() => joinFacts([props.rule.watch && 'Watchlist',
      (props.rule.watch && CHANNEL_GROUPS[props.rule.channels]) || props.rule.channel,
      coming.value]))
    const rules = computed(() => {
      const {keep: ruleKeep} = props.rule
      const keep = ruleKeep === KEEP_DEFAULT ? scheduledStore.defaults?.keep : ruleKeep
      return joinFacts([paddingSummary(props.rule.start_early, props.rule.finish_late),
        `Keeps ${keepText(keep).toLowerCase()}`])
    })
    const pauseLabel = computed(() => (props.rule.paused ? 'Resume' : 'Pause'))
    const togglePause = async () => {
      const action = props.rule.paused ? 'resume-series' : 'pause-series'
      pausing.value = true
      try {
        await api('POST', `series/${props.rule.uuid}/${props.rule.paused ? 'resume' : 'pause'}`)
        toast(DONE[action](title.value))
        await refreshAfterChange()
      } catch (error) {
        toast(error.message)
        refreshAfterRefusal(error)
      } finally {
        pausing.value = false
      }
    }
    const options = () => openSeriesOptions(props.rule)
    const cancel = () => askToConfirm({
      title: 'Cancel this series?',
      body: `${title.value} on ${props.rule.channel}. ` +
        'No more episodes are recorded. Recorded ones are kept.',
      action: 'Cancel series',
      keep: 'Keep series',
      onConfirm: async () => {
        try {
          await api('DELETE', `series/${props.rule.uuid}`)
        } catch (error) {
          refreshAfterRefusal(error)
          throw error
        }
        toast(DONE['cancel-series'](title.value))
        await refreshAfterChange()
      },
    })
    return {pausing, title, facts, rules, pauseLabel, togglePause, options, cancel}
  },
}

const WatchlistForm = {
  template: `
    <section class="scheduled-section">
      <h2 class="section-title">Watchlist</h2>
      <p class="detail priority-note">Add a word or a name. Programmes with it are recorded
        when they air on {{ channels }}.</p>
      <section class="card appears-card">
        <form class="appears-form" @submit.prevent="add">
          <label class="field-label" for="appears-title">Word or name</label>
          <div class="appears-row">
            <input class="text-input" id="appears-title" name="title" :maxlength="limit"
              autocomplete="off" placeholder="Word or name" v-model="title">
            <button class="button primary" type="submit" :disabled="looking">Add</button>
          </div>
        </form>
      </section>
    </section>
  `,
  setup() {
    const title = ref('')
    const looking = ref(false)
    const channels = computed(() =>
      CHANNEL_GROUPS[scheduledStore.defaults?.channels] || 'any channel')
    const add = async () => {
      const typed = title.value.trim()
      if (typed.length < 2) return toast('Type a word or a name of 2 letters or more.')
      looking.value = true
      try {
        await openWatchWords(typed, () => { title.value = '' })
      } catch (error) {
        toast(error.message)
      } finally {
        looking.value = false
      }
    }
    return {title, looking, channels, add, limit: String(WATCH_TITLE_LIMIT)}
  },
}

const ScheduledView = {
  components: {ScheduledRow, SeriesRow, WatchlistForm},
  template: `
    <div v-if="store.loaded" class="list-head">
      <p class="summary recordings-summary">{{ summary }}</p>
      <button class="button quiet head-button" type="button" :disabled="opening"
        @click="recordByTime">Record by time</button>
    </div>
    <div class="list" id="scheduled-list">
      <template v-if="store.loaded">
        <section v-if="store.clashes.length" class="scheduled-section">
          <h2 class="section-title">Recording clashes</h2>
          <section class="card">
            <div v-for="clash in store.clashes" :key="clash.start + ':' + clash.stop"
              class="episode">
              <div class="episode-text">
                <p class="episode-name">{{ clashWhen(clash) }} · {{ clashSize(clash) }}</p>
                <p class="detail clash-mark">{{ clashSkipped(clash) }}</p>
                <p class="detail">{{ clashNetworks(clash) }}</p>
              </div>
            </div>
          </section>
        </section>
        <section v-for="group in groups" :key="group.name" class="scheduled-section">
          <h2 class="section-title">{{ group.name }}</h2>
          <section class="card">
            <scheduled-row v-for="recording in group.entries" :key="recording.uuid"
              :recording="recording" :with-day="group.withDay" :now="now" />
          </section>
        </section>
        <section v-if="store.series.length" class="scheduled-section">
          <h2 class="section-title">Series</h2>
          <section class="card">
            <series-row v-for="rule in store.series" :key="rule.uuid" :rule="rule" />
          </section>
        </section>
        <div v-if="isEmpty" class="empty">
          <p>Nothing scheduled. Record from the Guide.</p>
          <a class="button primary" href="#guide">Open the Guide</a>
        </div>
        <watchlist-form />
        <section v-if="store.series.length && store.priority.length > 1" class="scheduled-section">
          <h2 class="section-title">Recording priority</h2>
          <p class="detail priority-note">When recordings clash, higher ranked shows record while
            lower ranked ones are skipped.</p>
          <section class="card">
            <div v-for="(item, index) in store.priority" :key="item.id"
              class="episode priority-row">
              <div class="episode-text"><p class="episode-name">{{ itemTitle(item) }}</p></div>
              <button class="small-button" type="button"
                :aria-label="'Move ' + itemTitle(item) + ' up'"
                :disabled="!moveChoices(index, store.priority.length).up"
                @click="move(item, 'up')">↑</button>
              <button class="small-button" type="button"
                :aria-label="'Move ' + itemTitle(item) + ' down'"
                :disabled="!moveChoices(index, store.priority.length).down"
                @click="move(item, 'down')">↓</button>
            </div>
          </section>
        </section>
      </template>
    </div>
  `,
  setup() {
    const store = scheduledStore
    const now = computed(() => (store.recordings && Math.floor(Date.now() / 1000)))
    const groups = computed(() => scheduledGroups(store.recordings))
    const isEmpty = computed(() =>
      !store.clashes.length && !groups.value.length && !store.series.length)
    const clashWhen = (clash) =>
      `${guideDayText(clash.start)} ${spanText(clash.start, clash.stop, store.clock)}`
    const clashSize = (clash) => clashSizeText(clash)
    const clashSkipped = (clash) => {
      const skipped = skippedNetworksText(clash)
      return skipped ? `${skipped} skipped` : 'Nothing skipped'
    }
    const clashNetworks = (clash) => clash.networks.map((network) =>
      `${network.name}: ${network.shows}${network.skipped ? ' (skipped)' : ''}`).join(' · ')
    const itemTitle = (item) => item.title || 'Series recording'
    const summary = computed(() => (waitingCount.value ? `${waitingCount.value} scheduled` : ''))
    const opening = ref(false)
    const recordByTime = async () => {
      opening.value = true
      try {
        await openRecordByTime()
      } catch (error) {
        toast(error.message)
      } finally {
        opening.value = false
      }
    }
    const move = async (item, direction) => {
      try {
        await api('POST', `priority/${item.id}/${direction}`)
        await loadScheduled()
      } catch (error) {
        toast(error.message)
        refreshAfterRefusal(error)
      }
    }
    return {store, now, groups, isEmpty, clashWhen, clashSize, clashSkipped, clashNetworks,
      itemTitle, move, moveChoices, summary, opening, recordByTime}
  },
}

const scheduledGroups = (recordings) => {
  const today = dayStart(new Date()).getTime() / 1000
  const dayOf = (moment) => Math.floor((dayStart(new Date(moment * 1000)).getTime() / 1000 -
    today) / (24 * HOUR) + 0.5)
  const groupOf = (recording) => {
    if (recording.recording) return 'Recording now'
    const day = dayOf(recording.start)
    if (day <= 0) return 'Today'
    if (day === 1) return 'Tomorrow'
    return day < WEEK_DAYS ? 'Later this week' : 'Later'
  }
  const groups = new Map(GROUP_ORDER.map((name) => [name, []]))
  for (const recording of recordings) groups.get(groupOf(recording)).push(recording)
  return [...groups].filter(([, entries]) => entries.length)
    .map(([name, entries]) => ({name, entries, withDay: name.startsWith('Later')}))
}
