import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'
import {clockText} from '../parental.js'
import {NAME_LIMIT, STATE_TEXT, byTime, canRecord, changeForm, chooseStart, clashText, diskText,
  guideText, lengthText, record, recordLabel} from '../record-by-time.js'

const TimePicker = {
  props: {id: String, label: String, value: String, clock: Number},
  emits: ['choose'],
  template: `
    <div class="padding-field">
      <label class="field-label" :for="id">{{ label }}</label>
      <div class="select time-picker">
        <span class="time-picker-text" aria-hidden="true">{{ clockText(value, clock) }}</span>
        <input class="time-picker-input" type="time" step="60" required :id="id" :value="value"
          @change="pick($event.target)">
      </div>
    </div>
  `,
  setup(props, {emit}) {
    const pick = (field) => {
      const time = field.value.slice(0, 5)
      if (time) return emit('choose', time)
      field.value = props.value
    }
    return {clockText, pick}
  },
}

export const RecordByTimeSheet = {
  components: {TimePicker},
  template: `
    <h2 id="series-options-title">Record by time</h2>
    <div class="by-time-form">
      <div class="padding-field">
        <label class="field-label" for="by-time-channel">Channel</label>
        <select class="select" id="by-time-channel" :value="form.channel"
          @change="changeForm({channel: $event.target.value})">
          <option v-for="channel in store.channels" :key="channel.uuid"
            :value="channel.uuid">{{ channel.number }}&ensp;{{ channel.name }}</option>
        </select>
      </div>
      <div class="padding-field">
        <label class="field-label" for="by-time-day">Day</label>
        <select class="select" id="by-time-day" :value="form.day"
          @change="changeForm({day: $event.target.value})">
          <option v-for="[day, text] in store.days" :key="day" :value="day">{{ text }}</option>
        </select>
      </div>
      <div class="padding-fields">
        <time-picker id="by-time-start" label="Start time" :value="form.start"
          :clock="store.clock" @choose="chooseStart" />
        <time-picker id="by-time-end" label="End time" :value="form.end"
          :clock="store.clock" @choose="(end) => changeForm({end})" />
      </div>
      <div class="padding-field">
        <label class="field-label" for="by-time-name">Name</label>
        <input class="text-input" id="by-time-name" autocomplete="off" :maxlength="nameLimit"
          :placeholder="defaultName" :value="form.name ?? defaultName"
          @input="changeForm({name: $event.target.value})">
      </div>
      <div class="by-time-check" role="status">
        <template v-if="check">
          <p class="episode-name">{{ lengthText(check) }}</p>
          <p v-if="stateText" class="detail clash-mark">{{ stateText }}</p>
          <p v-if="clashText(check)" class="detail clash-mark">{{ clashText(check) }}</p>
          <p v-if="guideText(check)" class="detail">{{ guideText(check) }}</p>
          <p v-if="diskText(check)" :class="['detail', {'clash-mark': !check.disk.fits}]">{{
            diskText(check) }}</p>
        </template>
      </div>
    </div>
    <div class="sheet-actions">
      <button class="button primary" type="button" :disabled="store.saving || !canRecord(check)"
        @click="record">{{ recordLabel(check) }}</button>
    </div>
  `,
  setup() {
    const form = computed(() => byTime.form)
    const check = computed(() => byTime.check)
    const defaultName = computed(() => check.value?.default_name ?? '')
    const stateText = computed(() => STATE_TEXT[check.value.state] ?? '')
    return {store: byTime, form, check, defaultName, stateText, nameLimit: String(NAME_LIMIT),
      canRecord, changeForm, chooseStart, clashText, diskText, guideText, lengthText, record,
      recordLabel}
  },
}
