import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'
import {factsIn} from '../format.js'
import {DamagedMark} from './damaged.js'

export const FactsLine = {
  components: {DamagedMark},
  props: {text: String, damaged: Boolean},
  template: `
    <span class="facts"><span v-if="damaged" class="fact"><damaged-mark /></span><span
      v-for="(fact, index) in facts" :key="index" class="fact"><span v-if="damaged || index"
      class="fact-dot"> · </span>{{ fact }}</span></span>
  `,
  setup: (props) => ({facts: computed(() => factsIn(props.text))}),
}
