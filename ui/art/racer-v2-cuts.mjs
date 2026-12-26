import {execFileSync} from 'node:child_process'
import {join} from 'node:path'
import {crop, keyed, resized, trim} from './racer-cut.mjs'
import {engravedKeys} from './racer-gear-cuts.mjs'

const DOME_SHEET = 'r19-racer-shield-dome-2'
const BREAK_SHEET = 'r19-racer-shield-break-2'
const PRIZE_SHEET = 'r19-racer-pickups-2'
const SHIELD_SHEET = 'r20-racer-shield-dome-badge-1'
const GATE_SHEET = 'r20-racer-gate-h-1'
const CAST_GATE_SHEET = 'r21-racer-gate-cast-1'
const CAST_GATE_BOX = [0, 0, 2048, 2048]
const GATE_WIDTH = 144
const KNOB_WIDTH = 32
const HUD_SHEET = 'r19-racer-hud-1'
const METER_SHEET = 'racer-1'
const DOME_WIDTH = 345
const PRIZE_WIDTHS = [128, 64, 32, 16]
const GEAR_NOW = 57
const SPEED_FRAME_HEIGHT = 54
const SHIELD_MARK_HEIGHT = 21
const GLOW_FLOOR = 40
const SOLID = 96
const GAP = 24

export const racerV2Cuts = ({raw, hudRaw}) => [
  ...prizeCuts(raw),
  ...gateCuts(raw),
  ...gearCuts(raw),
  speedFrameCut(hudRaw),
]

export const racerShieldCuts = raw => [...domeCuts(raw), ...breakCuts(raw)]
  .map(({name, image, widths}) => ({name, image, width: widths[0]}))

export const shieldMarkCut = raw => {
  const sheet = keyed(raw, SHIELD_SHEET, [0, 0, 2720, 1530])
  const top = Math.round(sheet.h / 2)
  const band = crop(sheet, 0, top, sheet.w, sheet.h - top)
  const [emblem] = runsIn(band, 0, band.h, SOLID)
  const image = trim(crop(band, emblem.from, 0, emblem.to - emblem.from, band.h), true)
  return resized(image, Math.round(image.w * SHIELD_MARK_HEIGHT / image.h))
}

export const gateParts = (raw, sheet) => {
  const image = keyed(raw, sheet, [0, 0, 2720, 1530])
  return runsIn(image, 0, image.h, SOLID).slice(0, 3)
    .map(run => trim(crop(image, run.from, 0, run.to - run.from, image.h), true))
}

const gateCuts = raw => {
  const plate = trim(keyed(raw, CAST_GATE_SHEET, CAST_GATE_BOX), true)
  const [, knob] = gateParts(raw, GATE_SHEET)
  return [{name: 'gear-gate', image: plate, widths: [GATE_WIDTH]},
    {name: 'gear-knob', image: knob, widths: [KNOB_WIDTH]}]
}

const domeCuts = raw => {
  const sheet = glowKeyed(raw, DOME_SHEET)
  const frames = framesOf(sheet, 4, GLOW_FLOOR)
  const box = sharedBox(frames, 'bottom')
  const scale = DOME_WIDTH / frames[0].w
  return frames.map((frame, i) => ({name: `shield-dome-${i + 1}`,
    image: cellOf(sheet, frame, box), widths: [Math.round(box.w * scale)]}))
}

const breakCuts = raw => {
  const sheet = glowKeyed(raw, BREAK_SHEET)
  const frames = framesOf(sheet, 5, GLOW_FLOOR)
  const box = sharedBox(frames, 'middle')
  const scale = DOME_WIDTH / frames[0].w
  return frames.map((frame, i) => ({name: `shield-break-${i + 1}`,
    image: cellOf(sheet, frame, box), widths: [Math.round(box.w * scale)]}))
}

const prizeCuts = raw => [['prize-shield', SHIELD_SHEET, 0], ['prize-life', PRIZE_SHEET, 1]]
  .flatMap(([name, sheetName, row]) => {
    const sheet = keyed(raw, sheetName, [0, 0, 2720, 1530])
    const half = Math.round(sheet.h / 2)
    const band = crop(sheet, 0, row * half, sheet.w, half)
    const runs = runsIn(band, 0, band.h, SOLID).slice(0, 4)
    const images = runs.map(run => trim(crop(band, run.from, 0, run.to - run.from, band.h), true))
    const box = {w: Math.max(...images.map(image => image.w)),
      h: Math.max(...images.map(image => image.h))}
    return images.map((image, i) => ({name: `${name}-${i + 1}`, image: centred(image, box),
      widths: PRIZE_WIDTHS.map(width => Math.round(width * box.w / images[0].w))}))
  })

const gearCuts = raw => {
  const sheet = keyed(raw, HUD_SHEET, [0, 0, 2720, 1530])
  const top = Math.round(sheet.h * 0.45)
  const band = crop(sheet, 0, top, sheet.w, sheet.h - top)
  const caps = runsIn(band, 0, band.h, SOLID).slice(0, 3)
    .map(run => trim(crop(band, run.from, 0, run.to - run.from, band.h), true))
  return engravedKeys(caps[2], GEAR_NOW)
}

const speedFrameCut = hudRaw => {
  const sheet = keyed(hudRaw, METER_SHEET, [0, 0, 2720, 1530])
  const runs = runsIn(sheet, 0, sheet.h, SOLID)
  const capsule = runs.reduce((wide, run) => run.to - run.from > wide.to - wide.from ? run : wide)
  const image = trim(crop(sheet, capsule.from, 0, capsule.to - capsule.from, sheet.h), true)
  return {name: 'speed-frame', image,
    widths: [Math.round(image.w * SPEED_FRAME_HEIGHT / image.h)]}
}

const glowKeyed = (raw, sheet) => {
  const [w, h] = [2720, 1530]
  const rgba = execFileSync('ffmpeg', ['-v', 'error', '-i', join(raw, `${sheet}.png`), '-vf',
    `crop=${w}:${h}:0:0,format=rgba`, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
  {maxBuffer: 1 << 28})
  for (let i = 0; i < rgba.length; i += 4) {
    const bright = Math.max(rgba[i], rgba[i + 1], rgba[i + 2])
    const alpha = bright < GLOW_FLOOR ? 0 : bright
    for (let c = 0; c < 3; c++) {
      rgba[i + c] = alpha ? Math.min(255, Math.round(rgba[i + c] * 255 / alpha)) : 0
    }
    rgba[i + 3] = alpha
  }
  return {rgba, w, h}
}

const framesOf = (image, count, floor) => runsIn(image, 0, image.h, floor)
  .sort((a, b) => (b.to - b.from) - (a.to - a.from)).slice(0, count)
  .sort((a, b) => a.from - b.from)
  .map(run => ({...run, ...rowsOf(image, run, floor)}))

const runsIn = (image, from, to, floor) => {
  const filled = column => {
    for (let y = from; y < to; y++) {
      if (image.rgba[(y * image.w + column) * 4 + 3] > floor) return true
    }
    return false
  }
  const runs = []
  let start = -1
  let quiet = 0
  for (let x = 0; x < image.w; x++) {
    if (filled(x)) {
      if (start < 0) start = x
      quiet = 0
      continue
    }
    if (start < 0) continue
    quiet++
    if (quiet < GAP) continue
    runs.push({from: start, to: x - quiet + 1})
    start = -1
    quiet = 0
  }
  if (start >= 0) runs.push({from: start, to: image.w - quiet})
  return runs.filter(run => run.to - run.from > GAP)
}

const rowsOf = (image, run, floor) => {
  let [top, bottom] = [image.h, -1]
  for (let y = 0; y < image.h; y++) {
    for (let x = run.from; x < run.to; x++) {
      if (image.rgba[(y * image.w + x) * 4 + 3] <= floor) continue
      top = Math.min(top, y)
      bottom = Math.max(bottom, y)
      break
    }
  }
  return {top, bottom, w: run.to - run.from, h: bottom - top + 1,
    middle: (run.from + run.to) / 2}
}

const sharedBox = (frames, anchor) => {
  const w = Math.max(...frames.map(frame => frame.w)) + 8
  const h = Math.max(...frames.map(frame => frame.h)) + 8
  const first = frames[0]
  const bottom = Math.max(...frames.map(frame => frame.bottom)) + 4
  const middle = Math.round((first.top + first.bottom) / 2)
  return {w: w + w % 2, h: h + h % 2, anchor, bottom, middle}
}

const cellOf = (sheet, frame, box) => {
  const left = Math.round(frame.middle - box.w / 2)
  const top = box.anchor === 'bottom' ? box.bottom - box.h : box.middle - Math.round(box.h / 2)
  return padded(sheet, left, top, box.w, box.h)
}

const padded = (image, x, y, w, h) => {
  const rgba = Buffer.alloc(w * h * 4)
  for (let row = 0; row < h; row++) {
    for (let column = 0; column < w; column++) {
      const [sx, sy] = [x + column, y + row]
      if (sx < 0 || sy < 0 || sx >= image.w || sy >= image.h) continue
      image.rgba.copy(rgba, (row * w + column) * 4, (sy * image.w + sx) * 4,
        (sy * image.w + sx) * 4 + 4)
    }
  }
  return {rgba, w, h}
}

const centred = (image, box) => {
  const out = {rgba: Buffer.alloc(box.w * box.h * 4), w: box.w, h: box.h}
  const left = Math.floor((box.w - image.w) / 2)
  const top = Math.floor((box.h - image.h) / 2)
  for (let row = 0; row < image.h; row++) {
    image.rgba.copy(out.rgba, ((top + row) * box.w + left) * 4, row * image.w * 4,
      (row + 1) * image.w * 4)
  }
  return out
}
