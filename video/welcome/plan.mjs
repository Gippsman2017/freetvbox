import {SCENES} from './script.mjs'

export const FPS = 25
const LEAD = 0.6
const GAP = 0.6
const TAIL = 1.1

export const planScenes = (voiceLines) => {
  const byId = Object.fromEntries(voiceLines.map((line) => [line.id, line]))
  let at = 0
  return SCENES.map((scene) => {
    const lines = []
    let cursor = at + LEAD
    scene.lines.forEach((text, index) => {
      const line = byId[`welcome.${scene.id}.${index}`]
      if (!line) throw new Error(`No voice line welcome.${scene.id}.${index}: run voice.mjs first`)
      lines.push({file: line.file, at: snap(cursor), offset: snap(cursor - at), duration: line.duration, text})
      cursor += line.duration + GAP
    })
    const end = snap(Math.max(cursor - GAP + TAIL, at + (scene.minimum ?? 0)))
    const planned = {...scene, start: at, duration: snap(end - at), lines}
    at = end
    return planned
  })
}

export const timingHeader = (scenes) => scenes.flatMap((scene) => {
  const name = scene.id.toUpperCase().replace(/-/g, '_')
  return [`#define TOUR_${name}_MS ${Math.round(scene.duration * 1000)}`,
    ...scene.lines.map((line, index) => `#define TOUR_${name}_LINE${index}_MS ${Math.round(line.offset * 1000)}`)]
}).join('\n') + '\n'

const snap = (seconds) => Math.round(seconds * FPS) / FPS
