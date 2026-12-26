import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'
import {settingsStore} from '../stores/settings.js'

export const IndexRow = {
  props: {page: {type: String, required: true}, label: String, href: String, current: Boolean},
  template: `
    <a class="index-row" :href="href" :data-page="page" :hidden="summary === null"
      :aria-current="current ? '' : null">
      <span class="index-row-label">{{ label }}</span>
      <span class="index-row-value">{{ summary ?? '' }}</span>
      <svg viewBox="0 0 24 24" class="index-chevron" aria-hidden="true"><path
        d="M9 6l6 6-6 6"/></svg>
    </a>
  `,
  setup: (props) => ({summary: computed(() => settingsStore.summaries[props.page])}),
}
