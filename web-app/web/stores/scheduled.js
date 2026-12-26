import {computed, reactive, watchEffect} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api} from '../dom.js'

export const scheduledStore = reactive({recordings: [], series: [], clashes: [], priority: [],
  defaults: null, clock: 12, loaded: false})

export const refreshScheduled = async () => {
  const reply = await api('GET', 'scheduled')
  Object.assign(scheduledStore, {
    recordings: reply.recordings ?? [],
    series: reply.series ?? [],
    clashes: reply.clashes ?? [],
    priority: reply.priority ?? [],
    clock: reply.clock ?? scheduledStore.clock,
    loaded: true,
    ...(reply.defaults && {defaults: reply.defaults}),
  })
  return reply
}

export const waitingCount = computed(() => scheduledStore.recordings
  .filter((recording) => !recording.recording && !recording.clash_skipped).length)

watchEffect(() => {
  const text = scheduledStore.loaded && waitingCount.value ? String(waitingCount.value) : ''
  for (const label of document.querySelectorAll('.scheduled-count')) label.textContent = text
})
