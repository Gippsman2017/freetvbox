import {computed, createApp, onMounted, onUnmounted, ref, watch} from '/vendor/vue.runtime.esm-browser.prod.js'
import {toast} from '../dom.js'
import {setSettingsSummary} from '../settings.js'
import {onOff} from '../settings-routes.js'
import {saveSetting, settingsStore, statusStore} from '../stores/settings.js'
import {copyTunerAddress, refreshTunerSharing, tunerSharingStore} from '../tuner-sharing.js'

const REFRESH_MS = 10000

export const mountTunerSharingView = (target) => createApp(TunerSharingView).mount(target)

const TunerSharingView = {
  template: `
    <section class="card">
      <p class="detail">Plex and Jellyfin can show live TV from this box on your home network.</p>
      <p class="detail">One app can watch one channel at a time. If the TV or a recording needs the
        tuner, live TV in the&nbsp;app&nbsp;stops.</p>
      <p v-if="on && store.watching" class="tuner-sharing-now">In use now: {{ store.watching }}</p>
      <button v-if="on === false" class="button primary" type="button" :disabled="saving"
        @click="turn(true)">Turn on</button>
      <button v-if="on" class="button danger" type="button" :disabled="saving"
        @click="turn(false)">Turn off</button>
    </section>
    <section v-if="on" class="card">
      <h2>Address</h2>
      <p class="tuner-sharing-address">{{ address || 'Not connected' }}</p>
      <p v-if="address" class="detail">Tuner type: HDHomeRun</p>
      <button v-if="address" class="button quiet" type="button"
        @click="copyTunerAddress(address)">Copy the address</button>
    </section>
    <section v-if="on" class="card">
      <h2>Set it up</h2>
      <p class="detail"><strong>Plex:</strong> open Settings, then Live TV &amp; DVR, and
        add&nbsp;a&nbsp;tuner.</p>
      <p class="detail"><strong>Jellyfin:</strong> open Dashboard, then Live TV, and add a
        tuner&nbsp;device.</p>
      <p class="detail">Record on Freetvbox, not in these apps. A recording in Plex or Jellyfin also
        stops when the box needs&nbsp;the&nbsp;tuner.</p>
    </section>
  `,
  setup() {
    const saving = ref(false)
    const on = computed(() => settingsStore.values?.share_tuners)
    const address = computed(() => statusStore.reply?.network?.address ?? '')
    watch(on, (sharing) => {
      if (sharing !== undefined) setSettingsSummary('plex-and-jellyfin', onOff(sharing))
    }, {immediate: true})
    const turn = async (wanted) => {
      saving.value = true
      try {
        await saveSetting('share_tuners', wanted)
        await refreshTunerSharing()
      } catch (error) {
        toast(error.message)
      } finally {
        saving.value = false
      }
    }
    const refreshWhileShown = () => {
      if (settingsStore.page.key === 'plex-and-jellyfin' && on.value && !document.hidden) {
        refreshTunerSharing().catch(() => {})
      }
    }
    let timer = 0
    onMounted(() => { timer = setInterval(refreshWhileShown, REFRESH_MS) })
    onUnmounted(() => clearInterval(timer))
    return {store: tunerSharingStore, saving, on, address, turn, copyTunerAddress}
  },
}
