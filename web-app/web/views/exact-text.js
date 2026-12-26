import {computed} from '/vendor/vue.runtime.esm-browser.prod.js'
import {exactParts} from '../exact-text.js'

export const ExactText = {
  props: {text: {type: String, required: true}},
  template: `<template v-for="(part, index) in parts" :key="index"><span v-if="part.exact"
    class="exact-text">{{ part.words }}</span><template v-else>{{ part.words }}</template></template>`,
  setup: (props) => ({parts: computed(() => exactParts(props.text))}),
}
