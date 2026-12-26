import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'

export const ChoiceRow = {
  props: {label: String, note: String, choices: Array, value: null, busy: Boolean},
  emits: ['choose'],
  template: `
    <label class="setting-row choice-row">
      <span class="setting-text">
        <span class="setting-label">{{ label }}</span>
        <span class="setting-note">{{ note }}</span>
      </span>
      <select class="select setting-select" :value="chosen" :disabled="busy"
        @change="pick($event.target)">
        <option v-for="(choice, index) in choices" :key="index" :value="String(index)">{{
          choice[1] }}</option>
      </select>
    </label>
  `,
  setup(props, {emit}) {
    const chosen = computed(() =>
      String(Math.max(0, props.choices.findIndex(([choice]) => choice === props.value))))
    const pick = (field) => {
      const wanted = props.choices[Number(field.value)][0]
      field.value = chosen.value
      emit('choose', wanted)
    }
    return {chosen, pick}
  },
}

export const SwitchRow = {
  props: {label: String, note: String, on: Boolean, busy: Boolean},
  emits: ['choose'],
  template: `
    <label class="setting-row switch-row">
      <span class="setting-text">
        <span class="setting-label">{{ label }}</span>
        <span v-if="note" class="setting-note">{{ note }}</span>
      </span>
      <input class="switch" type="checkbox" role="switch" :checked="on" :disabled="busy"
        @change="flip($event.target)">
    </label>
  `,
  setup(props, {emit}) {
    const flip = (field) => {
      const wanted = field.checked
      field.checked = props.on
      emit('choose', wanted)
    }
    return {flip}
  },
}

export const TimeField = {
  props: {label: String, choices: Array, value: String, busy: Boolean},
  emits: ['choose'],
  template: `
    <label class="time-field">
      <span class="setting-note">{{ label }}</span>
      <select class="select" :value="value" :disabled="busy" @change="pick($event.target)">
        <option v-for="[time, text] in choices" :key="time" :value="time">{{ text }}</option>
      </select>
    </label>
  `,
  setup(props, {emit}) {
    const pick = (field) => {
      const wanted = field.value
      field.value = props.value
      emit('choose', wanted)
    }
    return {pick}
  },
}
