import {execFileSync} from 'node:child_process'
import {mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readCells, writeAtlas} from './atlas.mjs'
import {endSmoke} from './racer-crash-smoke.mjs'
import {clearOfEdges, crop, keyed, premultiplied, resized, straight, trim} from './racer-cut.mjs'
import {racerV2Cuts} from './racer-v2-cuts.mjs'

const SHELF_WIDTH = 512
const SPRITE_QUALITY = 90
const SMALLEST = 12
const PLAYER_WIDTH = 300
const LEAN_DEGREES = [1, 2, 3, 4]
const ART = new URL('.', import.meta.url).pathname
const SIZES = [{name: '1080', scale: 1}, {name: '720', scale: 2 / 3}]

const OBJECTS = [
  {name: 'car-player', sheet: 'racer-cars-1', box: [900, 100, 920, 580], widths: [PLAYER_WIDTH]},
  {name: 'car-blue', sheet: 'racer-cars-1', box: [350, 810, 800, 630], widths: mips(300)},
  {name: 'car-orange', sheet: 'racer-cars-1', box: [1540, 740, 860, 700], widths: mips(300)},
  {name: 'sand', sheet: 'racer-kit-1', box: [240, 630, 680, 190], widths: mips(300)},
  {name: 'ice', sheet: 'racer-kit-1', box: [1020, 630, 680, 190], widths: mips(300)},
  {name: 'log', sheet: 'racer-kit-1', box: [1860, 560, 580, 270], widths: mips(300)},
  {name: 'cone', sheet: 'racer-kit-1', box: [460, 860, 250, 300], widths: mips(80)},
  {name: 'barrier', sheet: 'racer-kit-1', box: [1120, 870, 470, 280], widths: mips(128)},
  {name: 'chip', sheet: 'racer-kit-1', box: [2020, 880, 260, 260], widths: mips(128)},
  {name: 'ramp', sheet: 'racer-kit-1', box: [1030, 1180, 660, 310], widths: mips(300)},
  {name: 'chevron', sheet: 'racer-kit-1', box: [1250, 1240, 220, 90], widths: mips(128)},
]

const FLAME_SHEET = 'r10-racer-flames-1'
const FLAME_BOX = {width: 300, height: 420, below: 30}
const FLAME_WIDTH = 90

const FLAMES = [
  {name: 'flame-ignite', top: 58, centres: [453, 1360, 2267]},
  {name: 'flame-burn', top: 568, centres: [340, 1019, 1701, 2380]},
  {name: 'flame-cut', top: 1078, centres: [453, 1360, 2267]},
]

const GLINTS = [
  {name: 'star-1', box: [2010, 990, 240, 240], widths: [36]},
  {name: 'star-2', box: [2285, 1150, 160, 160], widths: [24]},
  {name: 'star-3', box: [2360, 957, 130, 130], widths: [18]},
]

const BODY_SHEET = 'r9-racer-sky-bodies-1.png'
const BODY_DISC = 72
const BODY_DISC_FLOOR = 170
const BODY_NOISE = 3
const BODY_CORE = 0.85
const BODIES = [
  {name: 'body-day', box: [0, 0, 1024, 1024]},
  {name: 'body-dusk', box: [1024, 0, 1024, 1024]},
  {name: 'body-night', box: [0, 1024, 1024, 1024]},
  {name: 'body-dawn', box: [1024, 1024, 1024, 1024]},
]

const CRASH_SHEET = [0, 0, 2720, 1530]
const CRASHES = [
  {name: 'crash-spin', sheet: 'r2-racer-crash-spin-1', band: [600, 985], rearWidth: 340,
    frames: [[40, 450], [455, 1000], [998, 1700], [1695, 2260], [2280, 2670]]},
  {name: 'crash-skid', sheet: 'r2-racer-crash-skid-1', band: [600, 1000], rearWidth: 376,
    frames: [[0, 474], [474, 1056], [1046, 1656], [1660, 2185], [2185, 2700]]},
  {name: 'crash-flip', sheet: 'r2-racer-crash-flip-1', band: [520, 1030], rearWidth: 430,
    frames: [[40, 590], [590, 1100], [1100, 1597], [1597, 2144], [2144, 2680]]},
]

function mips (largest) {
  const widths = []
  for (let width = largest; width >= SMALLEST; width = Math.round(width / 2)) widths.push(width)
  return widths
}

const buildRacerObjects = (raw, hudRaw, changed) => {
  const objects = OBJECTS.map(object => ({...object, image: cutObject(raw, object)}))
  const crashes = CRASHES.flatMap(crash => cutCrash(raw, crash))
  const glints = GLINTS.map(glint => ({...glint, image: cutGlint(raw, glint)}))
  const flames = FLAMES.flatMap(flame => cutFlames(raw, flame))
  const bodies = BODIES.map(body => cutBody(raw, body))
  const cuts = [...objects, ...leanCuts(objects[0]), ...crashes, ...glints, ...bodies,
    ...flames, ...racerV2Cuts({raw, hudRaw})]
  SIZES.forEach(size => writeSize(cuts, size, changed))
}

const cutObject = (raw, {name, sheet, box}) =>
  trim(name === 'chevron' ? keyed(raw, sheet, box)
    : clearOfEdges(keyed(raw, sheet, box), name), true)

const cutGlint = (raw, {box: [x, y, w, h]}) => {
  const rgba = execFileSync('ffmpeg', ['-v', 'error', '-i', join(raw, 'r2-racer-sky-items-1.png'),
    '-vf', `crop=${w}:${h}:${x}:${y},format=rgba`, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
  {maxBuffer: 1 << 28})
  for (let i = 0; i < rgba.length; i += 4) {
    rgba[i + 3] = rgba[i + 1]
    rgba.fill(255, i, i + 3)
  }
  return {rgba, w, h}
}

const cutBody = (raw, {name, box: [x, y, w, h]}) => {
  const rgba = execFileSync('ffmpeg', ['-v', 'error', '-i', join(raw, BODY_SHEET),
    '-vf', `crop=${w}:${h}:${x}:${y},format=rgba`, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
  {maxBuffer: 1 << 28})
  const disc = discOf({rgba, w, h})
  const image = centredOnDisc(glowKeyed({rgba, w, h}, disc), disc)
  return {name, image, widths: [Math.round(image.w * BODY_DISC / (disc.radius * 2))]}
}

const brightest = (rgba, i) => Math.max(rgba[i], rgba[i + 1], rgba[i + 2])

const discOf = ({rgba, w, h}) => {
  let [x0, x1, y0, y1] = [w, -1, h, -1]
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      if (brightest(rgba, (y * w + x) * 4) < BODY_DISC_FLOOR) continue
      x0 = Math.min(x0, x)
      x1 = Math.max(x1, x)
      y0 = Math.min(y0, y)
      y1 = Math.max(y1, y)
    }
  }
  return {x: (x0 + x1 + 1) / 2, y: (y0 + y1 + 1) / 2, radius: (x1 - x0 + y1 - y0 + 2) / 4}
}

const glowKeyed = ({rgba, w, h}, disc) => {
  const out = Buffer.alloc(rgba.length)
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4
      const glow = brightest(rgba, i) > BODY_NOISE ? brightest(rgba, i) / 255 : 0
      const away = Math.hypot(x + 0.5 - disc.x, y + 0.5 - disc.y)
      const inside = Math.min(1, Math.max(0, disc.radius * BODY_CORE + 0.5 - away))
      const alpha = Math.max(glow, inside)
      for (let c = 0; c < 3; c++) {
        out[i + c] = alpha ? Math.min(255, Math.round(rgba[i + c] / alpha)) : 0
      }
      out[i + 3] = Math.round(alpha * 255)
    }
  }
  return {rgba: out, w, h}
}

const centredOnDisc = (image, disc) => {
  let reach = 0
  for (let y = 0; y < image.h; y++) {
    for (let x = 0; x < image.w; x++) {
      if (!image.rgba[(y * image.w + x) * 4 + 3]) continue
      reach = Math.max(reach, Math.abs(x + 0.5 - disc.x), Math.abs(y + 0.5 - disc.y))
    }
  }
  const half = Math.floor(Math.min(reach, disc.x, disc.y, image.w - disc.x, image.h - disc.y))
  const left = Math.min(image.w - half * 2, Math.round(disc.x - half))
  const top = Math.min(image.h - half * 2, Math.round(disc.y - half))
  return crop(image, left, top, half * 2, half * 2)
}

const leanCuts = player => LEAN_DEGREES.flatMap(degrees => [['left', -degrees],
  ['right', degrees]].map(([side, angle]) => {
  const image = trim(rotated(player.image, angle), true)
  return {name: `car-player-${side}-${degrees}`, image,
    widths: [Math.round(image.w * PLAYER_WIDTH / player.image.w)]}
}))

const rotated = (image, degrees) => {
  const radians = degrees * Math.PI / 180
  const w = image.w + 2 * Math.ceil(image.h * Math.abs(Math.sin(radians)) / 2 + 2)
  const h = image.h + 2 * Math.ceil(image.w * Math.abs(Math.sin(radians)) / 2 + 2)
  const turned = execFileSync('ffmpeg', ['-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s',
    `${image.w}x${image.h}`, '-i', '-', '-vf', `rotate=${radians}:ow=${w}:oh=${h}:c=black@0`,
    '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], {input: premultiplied(image.rgba),
    maxBuffer: 1 << 28})
  return {rgba: straight(turned), w, h}
}

const cutCrash = (raw, {name, sheet, band, rearWidth, frames}) => {
  const whole = keyed(raw, sheet, CRASH_SHEET)
  return frames.map(([from, to], i) => {
    const frame = `${name}-${i + 1}`
    const cut = crop(endSmoke(whole, frame), from, band[0], to - from, band[1] - band[0])
    const image = trim(clearOfEdges(cut, frame), false)
    return {name: frame, image, widths: [Math.round(image.w * PLAYER_WIDTH / rearWidth)]}
  })
}

const cutFlames = (raw, {name, top, centres}) => centres.map((centre, i) => ({
  name: `${name}-${i + 1}`,
  image: keyed(raw, FLAME_SHEET, [centre - FLAME_BOX.width / 2, top + FLAME_BOX.below,
    FLAME_BOX.width, FLAME_BOX.height]),
  widths: [FLAME_WIDTH],
}))

const keepOthers = (file, changed, layers) => {
  if (!changed) return layers
  const old = new Map(readCells(join(ART, 'sprites', `${file}.jpg`)).map(cell => [cell.name, cell]))
  return layers.map(layer => new RegExp(changed).test(layer.name) ? layer : old.get(layer.name))
}

const writeSize = (cuts, {name, scale}, changed) => {
  const file = `racer-${name}-objects`
  const layers = keepOthers(file, changed, cuts.flatMap(cut => cut.widths.map((width, level) => ({
    name: cut.widths.length > 1 ? `${cut.name}-${level + 1}` : cut.name,
    image: resized(cut.image, Math.max(1, Math.round(width * scale)))}))))
  const work = mkdtempSync(join(tmpdir(), 'racer-objects-'))
  const placed = writeAtlas({layers: layers.map(({image}) => image), shelfWidth: SHELF_WIDTH,
    quality: SPRITE_QUALITY, work, name: file, outFile: join(ART, 'sprites', `${file}.jpg`)})
  const lines = layers.map(({name: cell, image}, i) =>
    `${cell} ${placed.places[i].x} ${placed.places[i].y} ${image.w} ${image.h}`)
  const text = `alpha ${placed.alphaTop}\n${lines.join('\n')}\n`
  writeFileSync(join(ART, 'sprites', `${file}.txt`), text)
  rmSync(work, {recursive: true})
}

buildRacerObjects(...process.argv.slice(2))
