import {execFileSync} from 'node:child_process'

export const TRIM_SILENCE = 'silenceremove=start_periods=1:start_threshold=-50dB,areverse,'
  + 'silenceremove=start_periods=1:start_threshold=-50dB,areverse,adelay=60:all=1,apad=pad_dur=0.08'

export const voiceLines = (scenes) => scenes.flatMap((scene) =>
  scene.lines.map((text, index) => ({id: `welcome.${scene.id}.${index}`, scene: scene.id, index, text})))

export const probeSeconds = (file) => Number(execFileSync('ffprobe',
  ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', file]).toString())
