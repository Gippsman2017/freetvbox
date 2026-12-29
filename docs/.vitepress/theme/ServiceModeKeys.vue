<script setup>
import { computed, onBeforeUnmount, onMounted, ref, useId, watch } from 'vue'
import { withBase } from 'vitepress'
import FetchRemotePicture from './FetchRemotePicture.vue'
import { PRINTED_ORDER, REMOTES, WINDOW_MS, stateAt, stillFor, timelineFor } from './serviceModeKeys.js'

const SIDE_BY_SIDE_PX = 560

const switchName = useId()
const figure = ref(null)
const chosen = ref('numbers')
const isWide = ref(true)
const isPlaying = ref(false)
const isOnScreen = ref(false)
const elapsed = ref(null)
let frame = 0
let lastTick = null
let observers = []

const view = computed(() => isWide.value ? 'both' : chosen.value)
const timeline = computed(() => timelineFor(view.value))
const state = computed(() => elapsed.value === null
  ? stillFor(view.value)
  : stateAt({ timeline: timeline.value, elapsed: elapsed.value }))
const presses = computed(() => timeline.value.steps
  .filter(({ key }) => key)
  .map(({ key, cover, pressFrom }) => ({ key, cover, left: `${pressFrom / WINDOW_MS * 100}%` })))

const tick = (now) => {
  const passed = lastTick === null ? 0 : now - lastTick
  lastTick = now
  elapsed.value = ((elapsed.value ?? 0) + passed) % timeline.value.loopMs
  frame = requestAnimationFrame(tick)
}

const stopClock = () => {
  cancelAnimationFrame(frame)
  lastTick = null
}

const observe = () => {
  const size = new ResizeObserver(([{ contentRect }]) => {
    isWide.value = contentRect.width >= SIDE_BY_SIDE_PX
  })
  const screen = new IntersectionObserver((entries) => {
    isOnScreen.value = entries.at(-1).isIntersecting
  }, { threshold: 0.35 })
  observers = [size, screen]
  observers.forEach((observer) => observer.observe(figure.value))
}

watch(view, () => {
  if (elapsed.value !== null) elapsed.value = 0
})

watch(() => isPlaying.value && isOnScreen.value, (isRunning) => {
  stopClock()
  if (isRunning) frame = requestAnimationFrame(tick)
})

onMounted(() => {
  observe()
  isPlaying.value = !matchMedia('(prefers-reduced-motion: reduce)').matches
})

onBeforeUnmount(() => {
  stopClock()
  observers.forEach((observer) => observer.disconnect())
})
</script>

<template>
  <figure ref="figure" class="service-keys" aria-label="The Service Mode keys on two Fetch remotes">
    <div class="screen-only">
      <div class="for-screen-readers">
        <p>Press the keys in this order within 14 seconds. The arrows are on the ring around OK.</p>
        <ul>
          <li v-for="{ id, title, order } in REMOTES" :key="id">{{ title }}: {{ order }}.</li>
        </ul>
      </div>
      <fieldset class="switch">
        <legend class="for-screen-readers">Your remote</legend>
        <label v-for="{ id, title } in REMOTES" :key="id">
          <input v-model="chosen" type="radio" :name="switchName" :value="id" />
          <span>{{ title }}</span>
        </label>
      </fieldset>
      <div class="remotes">
        <div v-for="{ id, title } in REMOTES" :key="id" class="remote-side" :class="{ 'is-chosen': chosen === id }">
          <span class="remote-title" aria-hidden="true">{{ title }}</span>
          <FetchRemotePicture :remote="id" :state="state.remotes[id]" />
        </div>
      </div>
      <div class="caption" aria-hidden="true">
        <p class="caption-title">
          {{ state.caption.title }}<span v-if="state.caption.title === 'Red'" class="red-dot">&nbsp;●</span>
        </p>
        <p class="caption-note">{{ state.caption.note }}</p>
      </div>
      <div class="controls">
        <button type="button" class="play" @click="isPlaying = !isPlaying">
          <svg viewBox="0 0 16 16" aria-hidden="true"><path :d="isPlaying ? 'M4 2.500h3v11H4zM9 2.500h3v11H9z' : 'M4 2l10 6l-10 6z'" /></svg>
          <span>{{ isPlaying ? 'Pause' : 'Play' }}</span>
        </button>
        <div class="window" aria-hidden="true">
          <span class="window-fill" :style="{ transform: `scaleX(${state.windowShare})` }"></span>
          <span
            v-for="{ key, cover, left } in presses"
            :key="left"
            class="press"
            :class="{ 'is-cover': cover, 'is-red': key === 'red' }"
            :style="{ left }"
          ></span>
        </div>
        <span class="window-end" aria-hidden="true">14 seconds</span>
      </div>
    </div>
    <div class="print-only">
      <img :src="withBase('/diagrams/service-mode-keys-print.png')" alt="Both Fetch remotes, with the keys to press in order" />
      <figcaption>{{ PRINTED_ORDER }}</figcaption>
    </div>
  </figure>
</template>

<style scoped>
.service-keys {
  container-type: inline-size;
  max-width: 680px;
  margin: 24px auto;
  padding: 20px 0 18px;
  border-radius: 18px;
  overflow: hidden;
  background: var(--ftv-surface-1);
}

.for-screen-readers {
  position: absolute;
  width: 1px;
  height: 1px;
  margin: -1px;
  padding: 0;
  overflow: hidden;
  clip-path: inset(50%);
}

.for-screen-readers :is(p, li) {
  text-wrap: nowrap;
}

.switch {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 4px;
  width: min(300px, calc(100% - 32px));
  margin: 0 auto;
  padding: 4px;
  border: 0;
  border-radius: 12px;
  background: var(--ftv-surface-3);
}

.switch label {
  position: relative;
  cursor: pointer;
}

.switch input {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  margin: 0;
  opacity: 0;
  cursor: pointer;
}

.switch span {
  display: grid;
  place-items: center;
  min-height: 40px;
  border-radius: 9px;
  color: var(--ftv-text-2);
  font-size: 15px;
  font-weight: 600;
}

.switch input:checked + span {
  background: var(--ftv-bg);
  color: var(--ftv-text-1);
}

.switch input:focus-visible + span,
.play:focus-visible {
  outline: 2px solid var(--ftv-primary-text);
  outline-offset: 2px;
}

.remotes {
  display: flex;
  gap: 14px;
  justify-content: center;
  margin-top: 12px;
}

.remote-side {
  display: none;
  width: min(100%, 232px);
}

.remote-side.is-chosen {
  display: block;
}

.remote-title {
  display: none;
  color: var(--ftv-text-1);
  font-size: 16px;
  font-weight: 600;
  line-height: 24px;
  text-align: center;
}

.caption {
  min-height: 96px;
  padding: 12px 16px 0;
  text-align: center;
}

.caption p {
  margin: 0;
  text-wrap: balance;
}

.caption-title {
  color: var(--ftv-text-1);
  font-size: 20px;
  font-weight: 700;
  line-height: 28px;
}

.caption-note {
  color: var(--ftv-text-2);
  font-size: 15px;
  line-height: 22px;
}

.red-dot {
  color: #e5342c;
}

.controls {
  display: flex;
  align-items: center;
  gap: 14px;
  padding: 8px 20px 0;
}

.play {
  display: inline-flex;
  flex: none;
  align-items: center;
  gap: 8px;
  width: 92px;
  min-height: 44px;
  padding: 0 14px;
  border-radius: 10px;
  background: var(--ftv-surface-3);
  color: var(--ftv-text-1);
  font-size: 15px;
  font-weight: 600;
}

.play svg {
  width: 16px;
  height: 16px;
  fill: currentColor;
}

.window {
  position: relative;
  flex: 1;
  height: 6px;
  border-radius: 3px;
  background: var(--ftv-surface-4);
}

.window-fill {
  position: absolute;
  inset: 0;
  border-radius: 3px;
  background: var(--ftv-primary-text);
  transform-origin: left;
}

.press {
  position: absolute;
  top: -5px;
  width: 2px;
  height: 16px;
  margin-left: -1px;
  border-radius: 1px;
  background: var(--ftv-text-3);
}

.press.is-cover {
  background: var(--ftv-wordmark-orange);
}

.press.is-red {
  background: #e5342c;
}

.window-end {
  flex: none;
  color: var(--ftv-text-2);
  font-size: 14px;
}

@container (min-width: 560px) {
  .switch {
    display: none;
  }

  .remote-side {
    display: block;
    width: 252px;
  }

  .remote-title {
    display: block;
    margin-bottom: 12px;
  }

  .caption {
    min-height: 74px;
  }
}

@media print {
  .service-keys {
    max-width: none;
    padding: 0;
    background: none;
    break-inside: avoid;
  }

  figcaption {
    text-align: center;
    text-wrap: balance;
  }
}
</style>
