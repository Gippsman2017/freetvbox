<script setup>
import { VPImage } from 'vitepress/theme'

defineProps({
  name: { type: String, required: true },
  alt: { type: String, required: true },
  single: { type: Boolean, default: false }
})
</script>

<template>
  <figure class="diagram" :class="{ 'is-single': single }">
    <VPImage
      :class="{ wide: !single }"
      :image="{ light: `/diagrams/${name}-light.svg`, dark: `/diagrams/${name}-dark.svg`, alt }"
    />
    <VPImage
      v-if="!single"
      class="narrow"
      :image="{ light: `/diagrams/${name}-phone-light.svg`, dark: `/diagrams/${name}-phone-dark.svg`, alt }"
    />
  </figure>
</template>

<style scoped>
.diagram {
  margin: 24px auto;
  max-width: 680px;
}

.diagram.is-single {
  max-width: 440px;
}

.diagram :deep(img) {
  width: 100%;
  height: auto;
}

.diagram :deep(.narrow) {
  max-width: 368px;
  margin: 0 auto;
}

@media (min-width: 640px) {
  .diagram :deep(.narrow) {
    display: none;
  }
}

@media (max-width: 639px) {
  .diagram :deep(.wide) {
    display: none;
  }
}
</style>
