import {computed, createApp, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {starLabel, toggleFavourite} from '../favourites.js'
import {timeText} from '../format.js'
import {NO_PROGRAMME_INFORMATION} from '../on-now.js'
import {PLAY_LABELS, playOnTv} from '../on-tv.js'
import {filterNote, listedChannels} from '../radio-list.js'
import {favouritesStore} from '../stores/favourites.js'
import {onNowStore, refreshOnNow} from '../stores/on-now.js'
import {PlayIcon, StarIcon} from './icons.js'

const EMPTY_TEXT = {tv: 'No TV channels found. Scan for channels on the TV.',
  radio: 'No radio stations found. Scan for channels on the TV.'}

export const mountOnNowView = ({target, kind}) => createApp(OnNowList, {kind}).mount(target)

export const StarButton = {
  components: {StarIcon},
  props: {channel: {type: Object, required: true}, favourite: Boolean,
    onChange: {type: Function, required: true}},
  template: `
    <button class="icon-button star" type="button" :aria-label="label"
      :aria-pressed="String(favourite)" :disabled="store.busy"
      @click="toggle"><star-icon /></button>
  `,
  setup(props) {
    const label = computed(() => starLabel({name: props.channel.name, favourite: props.favourite}))
    const toggle = () => toggleFavourite({uuid: props.channel.uuid, favourite: props.favourite,
      onChange: props.onChange})
    return {store: favouritesStore, label, toggle}
  },
}

export const PlayChannelButton = {
  components: {PlayIcon},
  props: {channel: {type: Object, required: true}, kind: {type: String, required: true}},
  template: `
    <button :class="['button', 'quiet', kind === 'radio' ? 'listen' : 'on-tv']" type="button"
      :aria-label="spoken" :disabled="playing" @click="play"><play-icon
      aria-hidden="true" /><span class="play-words">{{ label }}</span></button>
  `,
  setup(props) {
    const playing = ref(false)
    const spoken = computed(() => (props.kind === 'radio'
      ? `Listen to ${props.channel.name}`
      : `Watch ${props.channel.name} on TV`))
    const play = async () => {
      playing.value = true
      await playOnTv({channel: props.channel.uuid, name: props.channel.name})
      playing.value = false
    }
    return {playing, spoken, play, label: computed(() => PLAY_LABELS[props.kind])}
  },
}

const OnNowRow = {
  components: {PlayChannelButton, StarButton},
  props: {channel: {type: Object, required: true}, kind: String, guide: Object, favourite: Boolean},
  template: `
    <div class="on-now-row">
      <span class="channel-tile">{{ channel.number }}</span>
      <span class="on-now-text">
        <span class="on-now-channel">{{ channel.name }}</span>
        <span class="on-now-title"><span v-if="airing.current?.mark === 'recording'"
          class="mark recording" aria-hidden="true"></span>{{ title }}</span>
        <span v-if="airing.current" class="on-now-bar" aria-hidden="true"><span
          :style="{width: share + '%'}"></span></span>
        <span v-if="airing.following" class="on-now-next-title">{{ next }}</span>
      </span>
      <star-button :channel="channel" :favourite="favourite" :on-change="refresh" />
      <play-channel-button :channel="channel" :kind="kind" />
    </div>
  `,
  setup(props) {
    const airing = computed(() => airingOn({channel: props.channel, events: props.guide.events,
      now: props.guide.now}))
    const title = computed(() => airing.value.current?.title ?? NO_PROGRAMME_INFORMATION)
    const share = computed(() => {
      const {current} = airing.value
      return Math.round((props.guide.now - current.start) / (current.stop - current.start) * 100)
    })
    const next = computed(() => {
      const {following} = airing.value
      return `Next ${timeText(following.start, props.guide.clock)}: ${following.title}`
    })
    return {airing, title, share, next, refresh: refreshOnNow}
  },
}

export const OnNowList = {
  components: {OnNowRow},
  props: {kind: {type: String, required: true}},
  template: `
    <template v-if="store.guide">
      <p v-if="!channels.length" class="empty">{{ emptyText }}</p>
      <div v-else class="on-now-list">
        <p v-if="note" class="summary on-now-note">{{ note }}</p>
        <div class="on-now">
          <on-now-row v-for="channel in channels" :key="channel.uuid" :channel="channel"
            :kind="kind" :guide="store.guide"
            :favourite="store.favourites.includes(channel.uuid)" />
        </div>
      </div>
    </template>
  `,
  setup(props) {
    const store = onNowStore
    const channels = computed(() => listedChannels({guide: store.guide,
      favourites: store.favourites, kind: props.kind}))
    const note = computed(() => filterNote({guide: store.guide, favourites: store.favourites,
      kind: props.kind}))
    return {store, channels, note, emptyText: EMPTY_TEXT[props.kind]}
  },
}

const airingOn = ({channel, events, now}) => {
  const [current, following] = events
    .filter((event) => event.channel === channel.uuid && event.stop > now)
    .sort((a, b) => a.start - b.start)
  const airing = current && current.start <= now
  return {current: airing ? current : null, following: airing ? following : current}
}
