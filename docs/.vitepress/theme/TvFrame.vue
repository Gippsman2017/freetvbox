<script setup>
import { withBase } from 'vitepress'
import { ref, onMounted, onUnmounted } from 'vue'

const props = defineProps({
  name: { type: String, default: 'hero' },
  ariaLabel: {
    type: String,
    default: 'Freetvbox on a TV: the menu, Live TV, the TV guide, recording a programme, Recordings and Games'
  }
})

const video = ref(null)
const NEAR_VIEW = '200px'
let stopWatching = () => {}

const media = (extension) => withBase(`/media/${props.name}.${extension}`)

const playWhileNearView = (el) => {
  const observer = new IntersectionObserver(([entry]) => {
    if (!entry.isIntersecting) return el.pause()
    el.preload = 'auto'
    el.play?.().catch(() => {})
  }, { rootMargin: NEAR_VIEW })
  observer.observe(el)
  return () => observer.disconnect()
}

onMounted(() => {
  const el = video.value
  if (!el) return
  el.muted = true
  const reduce = window.matchMedia?.('(prefers-reduced-motion: reduce)')
  if (reduce?.matches) return
  stopWatching = playWhileNearView(el)
})

onUnmounted(() => stopWatching())
</script>

<template>
  <figure class="tv">
    <div class="tv__body">
      <div class="tv__screen">
        <video
          ref="video"
          :poster="media('jpg')"
          loop
          muted
          playsinline
          preload="none"
          :aria-label="ariaLabel"
        >
          <source :src="media('webm')" type="video/webm" />
          <source :src="media('mp4')" type="video/mp4" />
        </video>
      </div>
    </div>
    <img class="tv__fetch tv__box tv__fetch--dark" :src="withBase('/diagrams/fetch-box-dark.svg')" alt="" />
    <img class="tv__fetch tv__box tv__fetch--light" :src="withBase('/diagrams/fetch-box-light.svg')" alt="" />
    <img class="tv__fetch tv__remote tv__fetch--dark" :src="withBase('/diagrams/fetch-remote-dark.svg')" alt="" />
    <img class="tv__fetch tv__remote tv__fetch--light" :src="withBase('/diagrams/fetch-remote-light.svg')" alt="" />
  </figure>
</template>

<style scoped>
.tv {
  position: relative;
  z-index: 1;
  width: 100%;
  margin: 0;
}

.tv__body {
  padding: 1.2%;
  border-radius: 10px;
  background: #05080b;
  box-shadow:
    inset 0 0 0 1px rgba(255, 255, 255, 0.1),
    0 0 0 1px rgba(255, 255, 255, 0.05),
    0 30px 56px -14px rgba(0, 0, 0, 0.6);
}

:root:not(.dark) .tv__body {
  box-shadow:
    inset 0 0 0 1px rgba(255, 255, 255, 0.12),
    0 0 0 1px rgba(11, 17, 23, 0.12),
    0 30px 48px -16px rgba(11, 17, 23, 0.32);
}

.tv__screen {
  position: relative;
  aspect-ratio: 16 / 9;
  overflow: hidden;
  border-radius: 4px;
  background: #0b1117;
}

.tv__screen video {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  transform: translateZ(0);
}

.tv { container-type: inline-size; }

.tv__fetch {
  position: absolute;
  height: auto;
  pointer-events: none;
  filter: drop-shadow(0 0.8cqw 1.6cqw rgba(0, 0, 0, 0.6));
}

:root:not(.dark) .tv__fetch {
  filter: drop-shadow(0 0.8cqw 1.4cqw rgba(11, 17, 23, 0.32));
}

.tv__box {
  right: 11cqw;
  bottom: -3.6cqw;
  width: 36cqw;
}

.tv__remote {
  right: 3.500cqw;
  bottom: -4cqw;
  width: 6.500cqw;
}

.tv__box.tv__fetch--dark {
  filter: drop-shadow(0 0.8cqw 1.6cqw rgba(0, 0, 0, 0.6)) brightness(1.08);
}

.tv__fetch--light { display: none; }

:root:not(.dark) .tv__fetch--dark { display: none; }

:root:not(.dark) .tv__fetch--light { display: block; }

</style>
