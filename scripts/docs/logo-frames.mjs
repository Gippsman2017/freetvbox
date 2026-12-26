import {readFileSync, writeFileSync} from 'node:fs'

const [theme, firstFrame, frameCount, outPath] = process.argv.slice(2)

const THEMES = {
  dark: {background: '#0b1117', colors: ['#3ba4ff', '#f28c28', '#f5c542']},
  light: {background: '#ffffff', colors: ['#1a87e6', '#d9730f', '#e0b000']},
}

const wordmarkPaths = () => {
  const logo = readFileSync(new URL('../../design/brand/logo.svg', import.meta.url), 'utf8')
  return [...logo.matchAll(/<path fill="#\w+" d="([^"]*)"/g)].map(([, d]) => d)
}

const page = ({background, colors, paths}) => `<!doctype html>
<meta charset="utf-8">
<style>html,body{margin:0;background:${background}}svg{display:block}</style>
<body></body>
<script>
const COLORS = ${JSON.stringify(colors)}
const PATHS = ${JSON.stringify(paths)}
const FIRST = ${Number(firstFrame)}
const COUNT = ${Number(frameCount)}
const WIDTH = 1600
const HEIGHT = 400
const SCALE = 2.875
const CHIP = {w: 137, h: 103, rx: 4 * SCALE}
const MARK_CENTER = {x: 800, y: 199.5}
const CHIP_PITCH = 64 * SCALE
const BASELINE = 284
const CAP_PX = 168.6
const GLYPH_SCALE = CAP_PX / 44.8
const CLIP_BOTTOM = 295.5
const BAR = {cy: 306.5, h: 17}
const ORBIT_RADIUS = 109
const SPIN_DEGREES_PER_FRAME = 19.2
const SPIN_START_ANGLES = [-160, -40, 80]
const SPIN_BLEND = [[15, 0], [16, 0.04], [17, 0.15], [18, 0.34], [19, 0.63], [20, 1],
  [33, 1], [34, 0.93], [35, 0.63], [36, 0.39], [37, 0.21], [38, 0.09], [39, 0.03], [40, 0]]
const BLUE_BAR_WIDTH = 470
const BLUE_BAR_CENTER_X = 535.5
const BLUE_CHIP_CENTER_X = MARK_CENTER.x - CHIP_PITCH
const FLIGHT = [
  [40, 616, 199.5, 137, 103], [41, 616.5, 203.5, 144, 94], [42, 616.5, 206.5, 152, 88],
  [43, 604.5, 189.5, 148, 94], [44, 575.5, 144.5, 134, 112], [45, 565.5, 128.5, 130, 120],
  [46, 562.5, 123.5, 128, 122], [47, 561.5, 125.5, 130, 122], [48, 558.5, 148.5, 172, 108],
  [49, 548.5, 207.5, 280, 74], [50, 540.5, 256.5, 372, 44], [51, 536.5, 284.5, 420, 28],
  [52, 533.5, 298.5, 446, 20], [53, 533, 304, 460, 17], [54, 535.5, 306.5, 470, 17]]
const LETTER_RISE_START = 52
const LETTER_RISE_FRAMES = 9.875
const BAR_OUT_START = 58.2
const BAR_OUT_FRAMES = 3.75
const SEGMENT_STAGGER_FRAMES = 1
const REVERSE_PIVOT = 155.5
const REVERSE_STAGGER_FRAMES = 1.5
const REVERSE_BOB_SHARE = 0.45
const REVERSE_FROM_FRAME = 94
const SPIN_FRAMES_END = 40
const FLIGHT_END = 54

const lerp = (a, b, t) => a + (b - a) * t
const clamp01 = (t) => Math.min(1, Math.max(0, t))

const bezier = (x1, y1, x2, y2) => (x) => {
  if (x <= 0) return 0
  if (x >= 1) return 1
  const at = (a, b, t) => 3 * a * (1 - t) ** 2 * t + 3 * b * (1 - t) * t ** 2 + t ** 3
  let lo = 0
  let hi = 1
  for (let i = 0; i < 30; i++) {
    const mid = (lo + hi) / 2
    if (at(x1, x2, mid) < x) lo = mid
    else hi = mid
  }
  return at(y1, y2, (lo + hi) / 2)
}

const riseOut = bezier(0.2, 0, 0, 1)
const riseSettle = bezier(0.4, 0, 0.6, 1)
const barOut = bezier(0.4, 0, 1, 1)

const sampleTable = (table, time) => {
  if (time <= table[0][0]) return table[0]
  const last = table[table.length - 1]
  if (time >= last[0]) return last
  const index = table.findIndex(([at]) => at > time)
  const [fromAt, ...from] = table[index - 1]
  const [toAt, ...to] = table[index]
  const t = (time - fromAt) / (toAt - fromAt)
  return [time, ...from.map((value, i) => lerp(value, to[i], t))]
}

const sampleBlend = (frame) => sampleTable(SPIN_BLEND.map(([at, m]) => [at, m]), frame)[1]

const measureSegments = () => {
  const probe = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
  document.body.append(probe)
  const boxes = PATHS.map((d) => {
    const path = document.createElementNS('http://www.w3.org/2000/svg', 'path')
    path.setAttribute('d', d)
    probe.append(path)
    return path.getBBox()
  })
  probe.remove()
  const minX = Math.min(...boxes.map((b) => b.x))
  const maxX = Math.max(...boxes.map((b) => b.x + b.width))
  const originX = MARK_CENTER.x - ((minX + maxX) / 2) * GLYPH_SCALE
  return boxes.map((box, index) => ({
    d: PATHS[index],
    left: originX + box.x * GLYPH_SCALE,
    right: originX + (box.x + box.width) * GLYPH_SCALE,
    originX,
  }))
}

const SEGMENTS = measureSegments()

const restCenterX = (index) => MARK_CENTER.x + (index - 1) * CHIP_PITCH

const spinState = (index, frame) => {
  const rest = {x: restCenterX(index), y: MARK_CENTER.y}
  const blend = sampleBlend(frame)
  const angle = (SPIN_START_ANGLES[index] + SPIN_DEGREES_PER_FRAME * (frame - 20)) * Math.PI / 180
  const orbit = {
    x: MARK_CENTER.x + ORBIT_RADIUS * Math.cos(angle),
    y: MARK_CENTER.y + ORBIT_RADIUS * Math.sin(angle),
  }
  return {cx: lerp(rest.x, orbit.x, blend), cy: lerp(rest.y, orbit.y, blend), w: CHIP.w, h: CHIP.h}
}

const flightState = (index, time, reversed) => {
  const [, blueX, blueY, blueW, blueH] = sampleTable(FLIGHT, time)
  const segment = SEGMENTS[index]
  const barWidth = segment.right - segment.left
  const barCenterX = (segment.left + segment.right) / 2
  const rest = restCenterX(index)
  const progress = clamp01((blueX - BLUE_CHIP_CENTER_X) / (BLUE_BAR_CENTER_X - BLUE_CHIP_CENTER_X))
  const stretched = blueW >= 160
  const stretch = (blueW - CHIP.w) / (BLUE_BAR_WIDTH - CHIP.w)
  const restY = MARK_CENTER.y
  const lifted = reversed && blueY < restY ? restY + (blueY - restY) * REVERSE_BOB_SHARE : blueY
  return {
    cx: lerp(rest, barCenterX, progress),
    cy: lifted,
    w: stretched ? CHIP.w + stretch * (barWidth - CHIP.w) : blueW,
    h: blueH,
  }
}

const chipMarkup = ({cx, cy, w, h}, color, opacity, scaleX) => {
  const width = w * scaleX
  const radius = Math.min(CHIP.rx, h / 2, width / 2)
  return '<rect x="' + (cx - width / 2) + '" y="' + (cy - h / 2) + '" width="' + width +
    '" height="' + h + '" rx="' + radius + '" fill="' + color + '" opacity="' + opacity + '"/>'
}

const letterShift = (progress) => {
  if (progress <= 0) return 1.1 * CLIP_BOTTOM
  if (progress < 0.62) return lerp(1.1, -0.05, riseOut(progress / 0.62)) * CLIP_BOTTOM
  return lerp(-0.05, 0, riseSettle((progress - 0.62) / 0.38)) * CLIP_BOTTOM
}

const letterMarkup = (index, time, clipId) => {
  const progress = (time - LETTER_RISE_START) / LETTER_RISE_FRAMES
  if (progress <= 0) return ''
  const segment = SEGMENTS[index]
  const shift = letterShift(progress)
  return '<g clip-path="url(#' + clipId + ')"><g transform="translate(0 ' + shift + ')">' +
    '<g transform="translate(' + segment.originX + ' ' + BASELINE + ') scale(' + GLYPH_SCALE + ')">' +
    '<path fill="' + COLORS[index] + '" d="' + segment.d + '"/></g></g></g>'
}

const chipMomentMarkup = (index, frame, time, reversed) => {
  const color = COLORS[index]
  if (!reversed && frame < SPIN_FRAMES_END) return chipMarkup(spinState(index, frame), color, 1, 1)
  if (time <= FLIGHT_END) return chipMarkup(flightState(index, time, reversed), color, 1, 1)
  const outProgress = clamp01((time - BAR_OUT_START) / BAR_OUT_FRAMES)
  if (outProgress >= 1) return ''
  const eased = barOut(outProgress)
  return chipMarkup(flightState(index, FLIGHT_END, reversed), color, 1 - eased, lerp(1, 0.3, eased))
}

const frameMarkup = (frame, serial) => {
  const reversed = frame >= REVERSE_FROM_FRAME
  const parts = [0, 1, 2].map((index) => {
    const time = reversed
      ? REVERSE_PIVOT - frame + REVERSE_STAGGER_FRAMES * index
      : frame - SEGMENT_STAGGER_FRAMES * index
    const clipId = 'clip' + serial + '_' + index
    const clip = '<clipPath id="' + clipId + '"><rect x="0" y="0" width="' + WIDTH +
      '" height="' + CLIP_BOTTOM + '"/></clipPath>'
    return clip + letterMarkup(index, time, clipId) + chipMomentMarkup(index, frame, time, reversed)
  })
  return '<svg xmlns="http://www.w3.org/2000/svg" width="' + WIDTH + '" height="' + HEIGHT +
    '" viewBox="0 0 ' + WIDTH + ' ' + HEIGHT + '">' + parts.join('') + '</svg>'
}

document.body.innerHTML = Array.from({length: COUNT}, (_, serial) => frameMarkup(FIRST + serial, serial)).join('')
</script>
`

writeFileSync(outPath, page({...THEMES[theme], paths: wordmarkPaths()}))
