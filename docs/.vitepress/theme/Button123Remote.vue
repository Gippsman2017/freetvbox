<script setup>
import CuppedHand from './CuppedHand.vue'

defineProps({
  state: { type: Object, required: true },
  keyClass: { type: Function, required: true },
  keyMove: { type: Function, required: true },
  arrowMove: { type: String, default: null }
})

const FACES = [
  { digit: '1', path: 'M-8 0H8M0 -8V8' }, { digit: '2', dot: 'red' }, { digit: '3', path: 'M-7 4L0 -4L7 4' },
  { digit: '4', path: 'M-9 -3h4l6 -6v18l-6 -6h-4zM8 -10L-6 9', isThin: true }, { digit: '5', dot: 'green' },
  { digit: '6', words: ['TV', 'Guide'] },
  { digit: '7', path: 'M-7 0H7' }, { digit: '8', dot: 'yellow' }, { digit: '9', path: 'M-7 -4L0 4L7 -4' },
  { digit: 'Clear', words: ['', 'Info'] }, { digit: '0', dot: 'blue' }, { digit: 'Av', words: ['', 'Text'] }
]
const KEYS = FACES.map((face, index) => ({
  ...face,
  names: face.dot === 'red' ? [face.digit, 'red'] : [face.digit],
  isWord: face.digit.length > 1,
  x: 42.5 + 57.5 * (index % 3),
  y: 111 + 46 * Math.floor(index / 3)
}))
const TIPS = {
  up: 'M91 301.500l9 -8l9 8', down: 'M91 406.500l9 8l9 -8',
  left: 'M47.5 345l-8 9l8 9', right: 'M152.5 345l8 9l-8 9'
}
const WEDGES = {
  up: 'M54 308A65 65 0 0 1 146 308L116.3 337.700A23 23 0 0 0 83.7 337.700Z',
  right: 'M146 308A65 65 0 0 1 146 400L116.3 370.300A23 23 0 0 0 116.3 337.700Z',
  down: 'M146 400A65 65 0 0 1 54 400L83.7 370.300A23 23 0 0 0 116.3 370.300Z',
  left: 'M54 400A65 65 0 0 1 54 308L83.7 337.700A23 23 0 0 0 83.7 370.300Z'
}
</script>

<template>
  <g>
    <path class="body" d="M0 552V27A27 27 0 0 1 27 0H173A27 27 0 0 1 200 27V552" />
    <circle class="lamp" cx="100" cy="41" r="3.5" />
    <g class="key mode" :class="keyClass('123')" :transform="keyMove({ x: 40.5, y: 60 }, '123')">
      <circle r="22" />
      <text class="mode-word" y="4.5">123…</text>
    </g>
    <g class="key" transform="translate(160.5 61)">
      <circle r="21" />
      <path class="mark" d="M-6.5 -8a10.5 10.5 0 1 0 13 0M0 -13v8" />
    </g>
    <rect class="frame" x="16" y="89.5" width="53" height="135" rx="7" />
    <rect class="frame" x="131" y="89.5" width="53" height="135" rx="7" />
    <g
      v-for="{ digit, names, isWord, path, isThin, dot, words, x, y } in KEYS"
      :key="digit"
      class="key"
      :class="keyClass(...names)"
      :transform="keyMove({ x, y }, ...names)"
    >
      <rect x="-24.5" y="-18.5" width="49" height="37" rx="6" />
      <g class="face" :class="{ 'is-dim': state.hasNumbers && !state.isStill }">
        <path v-if="path" class="mark" :class="{ 'is-thin': isThin }" :d="path" />
        <circle v-else-if="dot" :class="dot" r="6.5" />
        <template v-else>
          <text class="word" x="4" y="-2">{{ words[0] }}</text>
          <text class="word" y="10">{{ words[1] }}</text>
        </template>
      </g>
      <text v-if="state.hasNumbers" class="digit" :class="{ 'is-word': isWord }" :x="isWord ? -10 : -16.5" :y="isWord ? -6 : -2">{{ digit }}</text>
    </g>
    <rect class="housing" x="18.5" y="278" width="163" height="152" rx="26" />
    <path class="housing" d="M100 278v152M18.5 354h163" />
    <path class="mark is-thin" d="M38 291a3 3 0 0 1 6 0v6a3 3 0 0 1 -6 0zM34 297a7 7 0 0 0 14 0M41 304v4" />
    <text class="word" x="161" y="301">Menu</text>
    <text class="word" x="38" y="420">Back</text>
    <text class="word" x="163" y="420">Exit</text>
    <circle v-if="state.isRingLit" class="ring-light" cx="100" cy="354" r="70" />
    <circle class="ring" cx="100" cy="354" r="65" />
    <g :transform="arrowMove">
      <path v-if="WEDGES[state.key]" class="wedge" :d="WEDGES[state.key]" />
    </g>
    <path
      v-for="(tip, name) in TIPS"
      :key="name"
      class="tip"
      :class="{ 'is-pressed': state.key === name }"
      :transform="state.key === name ? arrowMove : null"
      :d="tip"
    />
    <circle class="ok" cx="100" cy="354" r="23" />
    <text class="ok-word" x="100" y="359">OK</text>
    <path class="solid" d="M46 453v14l-10 -7zM57 453v14l-10 -7zM91 453h4v14h-4zM98 453h4v14h-4zM106 453v14l11 -7zM143 453v14l10 -7zM154 453v14l10 -7zM62 489h12v12h-12z" />
    <circle class="record" cx="132" cy="495" r="9" />
    <text class="record-word" x="132" y="499.5">R</text>
    <path class="app-keys" d="M24 524h72v20h-72zM104 524h72v20h-72z" />
    <text class="app-word" x="60" y="538">Netflix</text>
    <text class="app-word" x="140" y="538">Apps</text>
    <CuppedHand :place="state.hand" />
  </g>
</template>

<style scoped>
.key > rect:first-child {
  stroke: #333d47;
}

.mode-word {
  font-size: 13px;
  font-weight: 700;
}

.mode > circle:first-child {
  stroke: #333d47;
}

.mark.is-thin {
  stroke-width: 2;
}

.word {
  font-size: 10.500px;
}

.digit {
  fill: var(--number);
  font-size: 18px;
  font-weight: 800;
}

.digit.is-word {
  font-size: 9px;
}

.is-dim {
  opacity: 0.4;
}

.frame {
  fill: none;
  stroke: #737c85;
  stroke-width: 2.5;
}

.housing {
  fill: none;
  stroke: #333d47;
}

.ring {
  fill: #d3d8dd;
}

.wedge {
  fill: var(--lit);
}

.tip {
  fill: none;
  stroke: #7c868f;
  stroke-width: 3;
  stroke-linecap: round;
  stroke-linejoin: round;
}

.tip.is-pressed {
  stroke: var(--on-lit);
}

.ok {
  fill: #0b1117;
}

.record {
  fill: #e5342c;
}

.record-word {
  font-size: 12px;
}

text.app-word {
  fill: #0b1117;
  font-size: 11px;
}

.app-keys {
  fill: #dfe4e8;
}
</style>
