<script setup>
import { computed } from 'vue'
import handPicture from './noto-palm-down-hand.svg'

const props = defineProps({
  place: { type: Object, default: null }
})

const TRAVEL = 460
const LIFT = 32

const move = computed(() => {
  const { away, lifted } = props.place ?? { away: 1, lifted: 1 }
  return `translate(${TRAVEL * away} ${-LIFT * lifted})`
})
</script>

<template>
  <g :transform="move" :visibility="place ? 'visible' : 'hidden'">
    <image
      class="hand"
      :href="handPicture"
      width="128"
      height="128"
      transform="rotate(-3 156 28) translate(399.6 -266) scale(-4.2 4.2)"
    />
  </g>
</template>
