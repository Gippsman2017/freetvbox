import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'
import {toast} from '../dom.js'
import {ALL_TUNERS_RECORDING, NO_RESPONSE, signalRow, speedNote, speedText} from '../status-text.js'
import {statusStore} from '../stores/settings.js'
import {checkAgain, statusChecks, testSpeed} from '../stores/status-checks.js'
import {FactsLine} from './facts.js'

const clockOf = () => Number(statusStore.reply?.freetvboxd?.settings?.clock)

const orToast = (action) => () => action().catch((error) => toast(error.message))

export const SignalGroups = {
  components: {FactsLine},
  template: `
    <template v-if="signal">
      <div class="signal-groups">
        <div v-for="row in rows" :key="row.key" class="signal-group">
          <p class="signal-line"><span class="signal-names">{{ row.names }}</span><span
            :class="['signal-reading', {'signal-weak': row.weak, 'signal-none': !row.errors}]">{{
            row.reading }}</span></p>
          <p class="signal-line signal-facts"><facts-line :text="row.tuning" /><span
            :class="['signal-errors', {'signal-weak': (row.weak || row.unsteady) && row.hasErrors}]">{{ row.errors }}</span></p>
          <span v-if="row.percent" class="signal-strength" aria-hidden="true"><span
            :class="{'signal-low': row.weak}" :style="{width: row.percent + '%'}"></span></span>
        </div>
      </div>
      <p v-if="!signal.tuner_free" class="detail signal-busy">{{ allRecording }}</p>
      <button v-else class="button quiet status-check-button" type="button"
        :disabled="signal.checking" @click="check">{{
        signal.checking ? 'Checking' : 'Check again' }}</button>
    </template>
    <p v-else class="detail">{{ noResponse }}</p>
  `,
  setup: () => {
    const signal = computed(() => statusChecks.signal)
    const rows = computed(() => signal.value.groups.map((group) => signalRow(group, clockOf())))
    return {signal, rows, check: orToast(checkAgain), noResponse: NO_RESPONSE,
      allRecording: `${ALL_TUNERS_RECORDING}.`}
  },
}

export const InternetSpeed = {
  template: `
    <div v-if="speed" :class="['internet-speed', {'speed-failed': speed.state === 'failed'}]">
      <div class="row"><span class="row-label">Internet speed</span><span class="row-value">{{
        text }}</span></div>
      <p v-if="note" class="detail">{{ note }}</p>
      <button class="button quiet status-check-button" type="button"
        :disabled="speed.state === 'testing'" @click="start">Test speed</button>
    </div>
  `,
  setup: () => {
    const speed = computed(() => statusChecks.speed)
    return {speed, text: computed(() => speedText(speed.value, clockOf())),
      note: computed(() => speedNote(speed.value)), start: orToast(testSpeed)}
  },
}
