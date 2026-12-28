<script setup>
defineProps({
  state: { type: Object, required: true },
  keyClass: { type: Function, required: true },
  keyMove: { type: Function, required: true },
  arrowMove: { type: String, default: null }
})

const DIGITS = ['1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '0', '#']
  .map((digit, index) => ({ digit, x: 58 + 41.5 * (index % 3), y: 432 + 33 * Math.floor(index / 3) }))
const COLOURS = [
  { colour: 'red', x: 40, y: 397 }, { colour: 'green', x: 80, y: 400 },
  { colour: 'yellow', x: 119, y: 400 }, { colour: 'blue', x: 159, y: 397 }
]
const ROUND_KEYS = [
  { x: 63, y: 154 }, { x: 99.5, y: 145 }, { x: 136, y: 154 }, { x: 28, y: 291 },
  { x: 43, y: 363 }, { x: 80, y: 367 }, { x: 119, y: 367 }, { x: 156, y: 363 },
  { x: 43, y: 84 }, { x: 156, y: 84 }, { x: 77, y: 105 }, { x: 122, y: 105 },
  { x: 39, y: 119 }, { x: 160, y: 119 }, { x: 148.5, y: 47 }, { x: 99.5, y: 76 }
]
const WORDS = [
  { word: 'Exit', x: 63, y: 156.5 }, { word: 'Back', x: 99.5, y: 147.5 }, { word: 'Info', x: 136, y: 156.5 },
  { word: 'Menu', x: 43, y: 365.5 }, { word: 'Lang', x: 80, y: 369.5 }, { word: 'Text', x: 119, y: 369.5 },
  { word: 'Clear', x: 156, y: 365.5 }, { word: 'AV', x: 99.5, y: 78.5 }, { word: 'PVR', x: 122, y: 107.5 },
  { word: '?', x: 160, y: 121.5 }, { word: 'EPG', x: 99.5, y: 41 }
]
const ARROWS = {
  up: { pad: 'M77 181Q99.5 158 122 181Q124 190 115 189Q99.5 182 84 189Q75 190 77 181Z', tip: 'M99.5 171l6 9h-12z' },
  down: { pad: 'M77 247Q99.5 270 122 247Q124 238 115 239Q99.5 246 84 239Q75 238 77 247Z', tip: 'M99.5 257l6-9h-12z' },
  left: { pad: 'M66.5 191.500Q43.5 214 66.5 236.500Q75.5 238.5 74.5 229.500Q67.5 214 74.5 198.500Q75.5 189.5 66.5 191.500Z', tip: 'M56.5 214l9-6v12z' },
  right: { pad: 'M132.5 191.500Q155.5 214 132.5 236.500Q123.5 238.5 124.5 229.500Q131.5 214 124.5 198.500Q123.5 189.5 132.5 191.500Z', tip: 'M142.5 214l-9-6v12z' }
}
</script>

<template>
  <g>
    <path class="body" d="M20 552C8 440 0 330 0 230C0 150 6 90 16 34C20 12 52 0 100 0C148 0 180 12 184 34C194 90 200 150 200 230C200 330 192 440 180 552" />
    <circle class="dial" cx="99.5" cy="214" r="84" />
    <circle v-for="{ x, y } in ROUND_KEYS" :key="`${x}-${y}`" class="round" :cx="x" :cy="y" r="13" />
    <circle class="tv-power" cx="50.5" cy="47" r="13" />
    <path class="mark thin" d="M47 42.500a6 6 0 1 0 7 0M50.5 39.500v6M145 42.500a6 6 0 1 0 7 0M148.5 39.500v6" />
    <rect class="round" x="86" y="28" width="27" height="20" rx="6" />
    <text v-for="{ word, x, y } in WORDS" :key="word" class="word" :x="x" :y="y">{{ word }}</text>
    <path class="mark thin" d="M71 101.500h12v7.500h-12zM71 101.500l6 4l6 -4M39 114.500l5 4.500l-5 4.500zM150 82h3l4 -3.500v11l-4 -3.500h-3zM38 84a5 5 0 1 0 10 0a5 5 0 1 0 -10 0" />
    <path class="round" d="M27 163l12 5q-6 14 -7 30h-15q1 -20 10 -35zM17 219h15q1 16 7 30l-11 6q-9 -16 -11 -36zM172 163l-12 5q6 14 7 30h15q-1 -20 -10 -35zM182 219h-15q-1 16 -7 30l11 6q9 -16 11 -36z" />
    <path class="mark thin" d="M23.5 184h7M27 180.500v7M23.5 233h7M168.5 184h7M172 180.500v7M168.5 233h7" />
    <circle v-if="state.isRingLit" class="ring-light" cx="99.5" cy="214" r="49" />
    <g v-for="({ pad, tip }, name) in ARROWS" :key="name" :transform="state.key === name ? arrowMove : null">
      <path class="pad" :class="{ 'is-pressed': state.key === name }" :d="pad" />
      <path class="tip" :class="{ 'is-pressed': state.key === name }" :d="tip" />
    </g>
    <circle class="round" cx="99.5" cy="214" r="17" />
    <text class="ok-word" x="99.5" y="219">OK</text>
    <rect class="solid" x="24" y="287" width="8" height="8" rx="1" />
    <circle class="round" cx="172" cy="291" r="13" />
    <circle class="red" cx="172" cy="291" r="6.5" />
    <path class="round" d="M48 292q8 2 9 6q2 16 10 32q-2 4 -5 3q-13 -14 -16 -37zM151 292q-8 2 -9 6q-2 16 -10 32q2 4 5 3q13 -14 16 -37zM79 306q20 -7 41 0q2 28 -10 40q-10 7 -21 0q-12 -12 -10 -40z" />
    <path class="solid" d="M95 311h3v9h-3zM101 311h3v9h-3zM96 325v10l8 -5z" />
    <g
      v-for="{ colour, x, y } in COLOURS"
      :key="colour"
      class="key"
      :class="keyClass(colour)"
      :transform="keyMove({ x, y }, colour)"
    >
      <ellipse rx="16" ry="14" />
      <ellipse :class="colour" rx="12.5" ry="10.5" />
    </g>
    <g
      v-for="{ digit, x, y } in DIGITS"
      :key="digit"
      class="key"
      :class="keyClass(digit)"
      :transform="keyMove({ x, y }, digit)"
    >
      <circle r="15" />
      <text class="digit" y="6">{{ digit }}</text>
    </g>
  </g>
</template>

<style scoped>
.dial {
  fill: #141b22;
}

.round,
.pad {
  fill: #232c36;
}

.pad {
  stroke: #46525e;
}

.pad.is-pressed {
  fill: var(--lit);
  stroke: #ffffff;
  stroke-width: 2;
}

.tip {
  fill: #dfe4e8;
}

.tip.is-pressed {
  fill: var(--on-lit);
}

.tv-power {
  fill: #6d1f1f;
}

.mark.thin {
  stroke: #aab4bd;
  stroke-width: 1.5;
}

.word {
  fill: #aab4bd;
  font-size: 7.500px;
}

.digit {
  font-size: 17px;
  font-weight: 700;
}
</style>
