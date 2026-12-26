<script setup>
import { computed, onUnmounted, ref, useId, watch } from 'vue'

const props = defineProps({
  title: { type: String, required: true },
  addresses: { type: Array, required: true },
  choice: { type: String, default: '' },
  page: { type: String, default: '' }
})

const RESULT_SHOWN_MS = 2500
const LONGEST_KEPT_END = 20
const choiceId = useId()
const chosen = ref(0)
const result = ref('')
let resultTimer

const address = computed(() => props.addresses[chosen.value].url)
const shownAddress = computed(() => splitForScreen(address.value))
const copyLabel = computed(() => ({ copied: 'Copied', failed: 'Not copied' })[result.value] ?? 'Copy')
const announcement = computed(() => ({
  copied: `Copied the address of ${props.title}`,
  failed: `The browser did not copy the address of ${props.title}`
})[result.value] ?? '')

const copyAddress = async () => {
  result.value = await writeToClipboard(address.value) ? 'copied' : 'failed'
  clearTimeout(resultTimer)
  resultTimer = setTimeout(clearResult, RESULT_SHOWN_MS)
}

const clearResult = () => {
  clearTimeout(resultTimer)
  result.value = ''
}

watch(chosen, clearResult)
onUnmounted(clearResult)

const writeToClipboard = async (text) => {
  try {
    await navigator.clipboard.writeText(text)
    return true
  } catch {
    return false
  }
}

const splitForScreen = (url) => {
  const text = url.replace(/^https?:\/\/(www\.)?/, '').replace(/\/$/, '')
  const lastSlash = text.lastIndexOf('/')
  if (lastSlash === -1) return { start: text, end: '' }
  const longestEnd = text.length - LONGEST_KEPT_END
  const wordStart = text.slice(longestEnd).search(/[-_/]/)
  const cut = lastSlash >= longestEnd || wordStart === -1 ? lastSlash : longestEnd + wordStart
  return { start: text.slice(0, cut), end: text.slice(cut) }
}
</script>

<template>
  <article class="source-card">
    <div class="source-card__picture"><slot name="picture" /></div>
    <div v-if="$slots.credit" class="source-card__credit"><slot name="credit" /></div>
    <header class="source-card__intro">
      <slot name="title" />
      <slot name="about" />
    </header>
    <dl class="source-card__facts"><slot name="facts" /></dl>
    <footer class="source-card__links">
      <div v-if="choice" class="source-card__choice">
        <label :for="choiceId">{{ choice }}</label>
        <select :id="choiceId" v-model="chosen">
          <option v-for="({ name }, index) in addresses" :key="name" :value="index">{{ name }}</option>
        </select>
      </div>
      <button
        type="button"
        class="source-card__copy"
        :class="result && `is-${result}`"
        :title="address"
        :aria-label="`Copy the address of ${title}: ${address}`"
        @click="copyAddress"
      >
        <span class="source-card__address" :style="{ '--end-length': shownAddress.end.length }">
          <span class="source-card__address-start">{{ shownAddress.start }}</span>
          <span class="source-card__address-end">{{ shownAddress.end }}</span>
        </span>
        <span class="source-card__copy-label">
          <svg viewBox="0 0 16 16" aria-hidden="true">
            <path v-if="result === 'copied'" d="m3 8.500 3.200 3.200L13 4.800" />
            <path v-else d="M5.500 5.500v-3h8v8h-3m-8-5h8v8h-8z" />
          </svg>
          {{ copyLabel }}
        </span>
      </button>
      <a class="source-card__open" :href="page || address" target="_blank" rel="noreferrer">
        Open page
      </a>
      <span class="source-card__status" role="status">{{ announcement }}</span>
    </footer>
  </article>
</template>

<style scoped>
.source-card {
  display: grid;
  grid-template: "picture intro" auto "picture facts" auto "credit facts" 1fr "links links" auto / 240px minmax(0, 1fr);
  column-gap: 22px;
  padding: 16px 16px 0;
  overflow: hidden;
  border-radius: 16px;
  background: var(--ftv-surface-1);
}

.source-card__picture {
  grid-area: picture;
}

.source-card__picture :deep(img) {
  display: block;
  width: 100%;
  aspect-ratio: 4 / 3;
  object-fit: cover;
  border-radius: 8px;
}

.source-card__credit {
  grid-area: credit;
}

.source-card__credit :deep(p) {
  margin: 8px 0 0;
  color: var(--ftv-text-3);
  font-size: 12px;
  line-height: 16px;
  text-wrap: balance;
}

.source-card__credit :deep(em) {
  font-style: normal;
}

.source-card__credit :deep(a) {
  color: inherit;
}

.source-card__intro {
  grid-area: intro;
  padding-top: 2px;
}

.source-card__intro :deep(:is(h3, h4)) {
  margin: 0;
  font-size: 20px;
  line-height: 26px;
  font-weight: 800;
  letter-spacing: -0.01em;
  text-wrap: balance;
}

.source-card__intro :deep(p) {
  margin: 4px 0 0;
  color: var(--ftv-text-2);
  font-size: 15px;
  line-height: 22px;
  text-wrap: pretty;
}

.source-card__facts {
  grid-area: facts;
  margin: 14px 0 0;
  font-size: 14px;
  line-height: 22px;
}

.source-card__facts :deep(div) {
  display: grid;
  grid-template-columns: 64px minmax(0, 1fr);
  column-gap: 12px;
}

.source-card__facts :deep(div + div) {
  margin-top: 5px;
}

.source-card__facts :deep(dt) {
  color: var(--ftv-text-3);
  font-weight: 500;
}

.source-card__facts :deep(dd) {
  margin: 0;
  color: var(--ftv-text-1);
  font-weight: 500;
  text-wrap: pretty;
}

.source-card__facts :deep(code) {
  padding: 1px 5px;
  font-size: 13px;
  -webkit-box-decoration-break: clone;
  box-decoration-break: clone;
}

.source-card__links {
  grid-area: links;
  position: relative;
  display: flex;
  align-items: stretch;
  gap: 8px;
  margin: 16px -16px 0;
  padding: 10px;
  background: color-mix(in srgb, var(--ftv-surface-2) 55%, transparent);
}

.source-card__choice,
.source-card__copy,
.source-card__open {
  height: 44px;
  border-radius: 10px;
}

.source-card__choice {
  position: relative;
  display: flex;
  flex: none;
  align-items: center;
  background: var(--ftv-surface-3);
}

.source-card__choice label {
  position: absolute;
  width: 1px;
  height: 1px;
  overflow: hidden;
  clip-path: inset(50%);
}

.source-card__choice::after {
  position: absolute;
  right: 14px;
  width: 7px;
  height: 7px;
  margin-top: -4px;
  border: solid var(--ftv-text-2);
  border-width: 0 2px 2px 0;
  transform: rotate(45deg);
  content: "";
  pointer-events: none;
}

.source-card__choice select {
  width: 100%;
  height: 100%;
  padding: 0 34px 0 14px;
  border-radius: 10px;
  appearance: none;
  background: transparent;
  font-family: inherit;
  color: var(--ftv-text-1);
  font-size: 14px;
  font-weight: 700;
  cursor: pointer;
}

.source-card__copy {
  display: flex;
  flex: 1;
  align-items: center;
  min-width: 0;
  overflow: hidden;
  background: var(--ftv-well);
  box-shadow: inset 0 0 0 1px var(--ftv-field-edge);
  color: var(--ftv-text-soft);
  text-align: left;
  cursor: pointer;
}

.source-card__address {
  display: flex;
  flex: 1;
  min-width: 0;
  padding: 0 12px 0 14px;
  font-family: var(--vp-font-family-mono);
  font-size: 13px;
  line-height: 20px;
  white-space: nowrap;
}

.source-card__address-start {
  max-width: calc(round(down, 100% - var(--end-length) * 1ch, 1ch) + 0.5px);
  overflow: hidden;
  text-overflow: ellipsis;
}

.source-card__address-end {
  flex: none;
}

.source-card__copy-label {
  display: flex;
  flex: none;
  align-items: center;
  justify-content: center;
  gap: 7px;
  min-width: 96px;
  height: 100%;
  padding: 0 14px;
  background: var(--ftv-primary);
  color: var(--ftv-on-primary);
  font-size: 14px;
  font-weight: 700;
  transition: background-color var(--ftv-motion) var(--ftv-ease);
}

.source-card__copy:hover .source-card__copy-label {
  background: var(--ftv-primary-hi);
}

.source-card__copy.is-failed .source-card__copy-label {
  background: var(--ftv-surface-3);
  color: var(--ftv-text-1);
}

.source-card__copy-label svg {
  width: 16px;
  height: 16px;
  fill: none;
  stroke: currentColor;
  stroke-width: 1.6;
  stroke-linejoin: round;
  stroke-linecap: round;
}

.source-card__open {
  display: flex;
  flex: none;
  align-items: center;
  padding: 0 14px;
  background: var(--ftv-surface-3);
  color: var(--ftv-text-1);
  font-size: 14px;
  font-weight: 700;
  white-space: nowrap;
  text-decoration: none;
  transition: background-color var(--ftv-motion) var(--ftv-ease);
}

.source-card__open:hover {
  background: var(--ftv-surface-4);
  color: var(--ftv-text-1);
}

.source-card__status {
  position: absolute;
  width: 1px;
  height: 1px;
  overflow: hidden;
  clip-path: inset(50%);
}

@media (max-width: 639px) {
  .source-card {
    grid-template: "picture intro" auto "facts facts" auto "credit credit" auto "links links" auto / 116px minmax(0, 1fr);
    column-gap: 14px;
    padding: 14px 14px 0;
  }

  .source-card__intro {
    padding-top: 0;
  }

  .source-card__intro :deep(:is(h3, h4)) {
    font-size: 18px;
    line-height: 22px;
  }

  .source-card__intro :deep(p) {
    font-size: 14px;
    line-height: 20px;
  }

  .source-card__links {
    flex-wrap: wrap;
    margin: 14px -14px 0;
  }

  .source-card__copy {
    flex: 1 0 100%;
    order: -1;
  }

  .source-card__choice,
  .source-card__open {
    flex: 1;
    justify-content: center;
  }

  .source-card__open {
    height: 40px;
    background: transparent;
    color: var(--ftv-primary-text);
  }

  .source-card__choice {
    flex: 1 0 60%;
    height: 40px;
  }
}

@media (max-width: 379px) {
  .source-card {
    grid-template-columns: 88px minmax(0, 1fr);
  }
}
</style>
