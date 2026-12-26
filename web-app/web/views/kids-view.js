import {computed, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {BEDTIME_NOTE, BEDTIME_PLAIN_ON_NOTE, BUTTONS_NOTE, EXIT_BUTTONS, KIDS_LEAD, LIMIT_NOTE,
  LOCK_NOTE, LOCK_PLAIN_ON_NOTE, POWER_ON_NOTE, bedtimeChoices, changeKids, chosenText, introOf,
  kids, kidsOffered, morningChoices, openFullMenu} from '../kids.js'
import {toast} from '../dom.js'
import {RATING_LIMITS} from '../parental.js'
import {ON_THE_TV} from '../settings-rows.js'
import {saveSetting, settingsStore} from '../stores/settings.js'
import {ChoiceRow, SwitchRow, TimeField} from './setting-fields.js'

export const KidsMenu = {
  components: {ChoiceRow, SwitchRow, TimeField},
  template: `
    <div v-if="!offered" class="card"><p class="detail">Change this on the TV.</p></div>
    <template v-else>
      <div class="card">
        <p class="detail">{{ lead }}</p>
        <switch-row label="Show Kids in the menu" :on="shown" :busy="store.busy"
          @choose="(on) => change({opens: on ? 'from_menu' : 'off'})" />
        <choice-row label="Kids menu rating limit" :note="notes.limit" :choices="limits"
          :value="store.state.rating_limit" :busy="store.busy"
          @choose="(value) => change({rating_limit: value})" />
      </div>
      <div class="card">
        <div v-for="list in lists" :key="list.label" class="setting-row tv-only-row">
          <span class="setting-text">
            <span class="setting-label">{{ list.label }}</span>
            <span class="setting-note">{{ onTheTv }}</span>
          </span>
          <span class="setting-value">{{ list.value }}</span>
        </div>
      </div>
      <div v-if="shown" class="card">
        <h2>Lock</h2>
        <switch-row label="Lock the kids menu" :note="lockNote" :on="locked" :busy="store.busy"
          @choose="(on) => change({locked: on})" />
        <switch-row v-if="locked" label="Open Kids when the box turns on" :note="notes.powerOn"
          :on="store.state.opens === 'power_on'" :busy="store.busy"
          @choose="(on) => change({opens: on ? 'power_on' : 'from_menu'})" />
        <choice-row v-if="locked" label="Buttons to leave Kids" :note="notes.buttons"
          :choices="exitButtons" :value="store.state.exit_buttons" :busy="store.busy"
          @choose="(value) => change({exit_buttons: value})" />
        <button v-if="locked" type="button" class="button quiet" :disabled="store.busy"
          @click="openFullMenu">Open the full menu</button>
      </div>
      <div v-if="shown && locked" class="card">
        <h2>Bedtime</h2>
        <switch-row label="Stop the kids menu at bedtime" :note="bedtimeNote"
          :on="store.state.bedtime" :busy="store.busy" @choose="(on) => change({bedtime: on})" />
        <div v-if="store.state.bedtime" class="time-fields">
          <time-field label="Sunday to Thursday" :choices="bedtimes"
            :value="store.state.bedtime_weekdays" :busy="store.busy"
            @choose="(value) => change({bedtime_weekdays: value})" />
          <time-field label="Friday and Saturday" :choices="bedtimes"
            :value="store.state.bedtime_weekends" :busy="store.busy"
            @choose="(value) => change({bedtime_weekends: value})" />
          <time-field label="Open again in the morning" :choices="mornings"
            :value="store.state.morning" :busy="store.busy"
            @choose="(value) => change({morning: value})" />
        </div>
      </div>
      <div v-if="shown && intro" class="card">
        <h2>Intro</h2>
        <switch-row label="Play the intro" :on="intro.plays" :busy="savingIntro"
          @choose="(on) => changeIntro('kids_intro', on)" />
        <switch-row v-if="intro.plays" label="Play music" :on="intro.music" :busy="savingIntro"
          @choose="(on) => changeIntro('kids_intro_music', on)" />
      </div>
    </template>
  `,
  setup() {
    const offered = computed(() => kidsOffered(kids.state))
    const clock = computed(() => settingsStore.values?.clock)
    const shown = computed(() => kids.state.opens !== 'off')
    const locked = computed(() => Boolean(kids.state.locked_now))
    const intro = computed(() => introOf(settingsStore.values))
    const savingIntro = ref(false)
    const changeIntro = async (name, on) => {
      savingIntro.value = true
      try {
        await saveSetting(name, on)
      } catch (error) {
        toast(error.message)
      } finally {
        savingIntro.value = false
      }
    }
    const lists = computed(() => [
      {label: 'Channels', value: chosenText(kids.state.channels)},
      {label: 'Recordings', value: chosenText(kids.state.series)},
      {label: 'Games', value: chosenText(kids.state.games)},
    ])
    return {store: kids, offered, shown, locked, lists, intro, savingIntro, changeIntro,
      change: changeKids, openFullMenu,
      exitButtons: EXIT_BUTTONS, lead: KIDS_LEAD,
      limits: RATING_LIMITS, onTheTv: ON_THE_TV,
      bedtimes: computed(() => bedtimeChoices(clock.value)),
      mornings: computed(() => morningChoices(clock.value)),
      notes: {buttons: BUTTONS_NOTE, powerOn: POWER_ON_NOTE, limit: LIMIT_NOTE},
      lockNote: computed(() => kids.state.opens === 'power_on'
        ? LOCK_NOTE
        : LOCK_PLAIN_ON_NOTE),
      bedtimeNote: computed(() => kids.state.opens === 'power_on'
        ? BEDTIME_NOTE
        : BEDTIME_PLAIN_ON_NOTE)}
  },
}
