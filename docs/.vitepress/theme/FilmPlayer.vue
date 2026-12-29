<script setup>
import { withBase } from 'vitepress'
import { computed } from 'vue'

const props = defineProps({
  name: { type: String, required: true },
  label: { type: String, required: true }
})

const media = (extension) => withBase(`/media/${props.name}.${extension}`)
const poster = computed(() => media('jpg'))
</script>

<template>
  <video class="film" controls playsinline preload="none" :poster="poster" :aria-label="label">
    <source :src="media('mp4')" type="video/mp4" />
    <track kind="captions" srclang="en" label="English" :src="media('vtt')" />
  </video>
  <p class="print-only browser-print"><img :src="poster" :alt="label" /></p>
</template>

<style scoped>
.film {
  display: block;
  width: 100%;
  aspect-ratio: 16 / 9;
  margin: 24px 0;
  border-radius: 10px;
  background: #05080b;
}

@media print {
  .film {
    display: none;
  }
}
</style>
