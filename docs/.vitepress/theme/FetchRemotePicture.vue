<script setup>
import { computed } from 'vue'
import NumberKeysRemote from './NumberKeysRemote.vue'
import Button123Remote from './Button123Remote.vue'

const props = defineProps({
  remote: { type: String, required: true },
  state: { type: Object, required: true }
})

const REMOTE_PICTURES = { numbers: NumberKeysRemote, 'button-123': Button123Remote }
const USED_KEYS = ['6', '9', '1', '5', 'red', '123']

const SIGNAL_WAVES = [
  'M82.3 -14.7A26 26 0 0 1 117.7 -14.7', 'M67.3 -30.8A48 48 0 0 1 132.7 -30.8',
  'M52.3 -46.9A70 70 0 0 1 147.7 -46.9'
]

const isPressed = (names) => names.includes(props.state.key)
const keyClass = (...names) => ({
  'is-pressed': isPressed(names),
  'is-used': props.state.isStill && names.some((name) => USED_KEYS.includes(name))
})
const keyMove = ({ x, y }, ...names) => {
  const depth = isPressed(names) ? props.state.press : 0
  return `translate(${x} ${y + 3 * depth}) scale(${1 - 0.07 * depth})`
}
const arrowMove = computed(() => {
  const push = { up: [0, -1], down: [0, 1], left: [-1, 0], right: [1, 0] }[props.state.key]
  if (!push) return null
  const [x, y] = push.map((side) => side * 3 * props.state.press)
  return `translate(${x} ${y})`
})
</script>

<template>
  <svg
    class="remote"
    :class="{ 'is-waiting': state.isWaiting }"
    viewBox="-50 -206 300 758"
    aria-hidden="true"
    focusable="false"
  >
    <component
      :is="REMOTE_PICTURES[remote]"
      :state="state"
      :key-class="keyClass"
      :key-move="keyMove"
      :arrow-move="arrowMove"
    />
    <template v-for="(wave, index) in SIGNAL_WAVES" :key="wave">
      <path v-if="state.waves[index]" class="wave" :d="wave" />
    </template>
  </svg>
</template>

<style>
.remote {
  --lit: #5ce1c6;
  --on-lit: #04201a;
  --number: #ffa04a;
  display: block;
  width: 100%;
  height: auto;
  overflow: visible;
  user-select: none;
}

.remote.is-waiting {
  opacity: 0.4;
}

.remote .body {
  fill: #0b1117;
  stroke: #46525e;
}

.remote .lamp {
  fill: #4b5763;
}

.remote .key > :is(rect, circle, ellipse):first-child {
  fill: #232c36;
}

.remote .mark {
  fill: none;
  stroke: #dfe4e8;
  stroke-width: 3;
  stroke-linecap: round;
  stroke-linejoin: round;
}

.remote .solid {
  fill: #c3ccd4;
}

.remote text {
  fill: #e8edf1;
  font-family: inherit;
  font-weight: 600;
  text-anchor: middle;
}

.remote .key.is-used > :is(rect, circle, ellipse):first-child {
  stroke: var(--lit);
  stroke-width: 2.5;
}

.remote .key.is-pressed > :is(rect, circle, ellipse):first-child {
  fill: var(--lit);
  stroke: #ffffff;
  stroke-width: 2;
}

.remote .key.is-pressed text {
  fill: var(--on-lit);
}

.remote .key.is-pressed .mark {
  stroke: var(--on-lit);
}

.remote .red {
  fill: #e5342c;
}

.remote .green {
  fill: #58b368;
}

.remote .yellow {
  fill: #f5c542;
}

.remote .blue {
  fill: #3ba4ff;
}

.remote .ring-light {
  fill: none;
  stroke: var(--lit);
  stroke-width: 4;
}

.remote .arrow {
  fill: #5b6773;
}

.remote .arrow.is-pressed {
  fill: var(--on-lit);
}

.remote .wave {
  fill: none;
  stroke: var(--ftv-primary-text);
  stroke-width: 5;
  stroke-linecap: round;
}

.remote .ok-word {
  font-size: 14px;
  font-weight: 700;
}
</style>
