import {mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readCells, readRgba, writeAtlas} from './atlas.mjs'
import {clearOfEdges, crop, keyed, resized, trim} from './racer-cut.mjs'
import {racerShieldCuts} from './racer-v2-cuts.mjs'

const SHELF_WIDTH = 1024
const QUALITY = 88
const ART = new URL('.', import.meta.url).pathname
const SIZES = [{name: '1080', scale: 1}, {name: '720', scale: 2 / 3}]
const PUFF_KINDS = ['sand', 'dirt', 'gravel', 'snow', 'spray']
const PUFF_COLUMNS = {from: 0, step: 680, width: 680}
const PUFF_BANDS = [[30, 306], [340, 290], [636, 268], [910, 300], [1212, 280]]
const PUFF_FRAMES = 3
const PUFF_WIDTH = 240
const CHUNK_KINDS = ['rock', 'asphalt', 'earth', 'granite']
const CHUNKS_A_KIND = 8
const CHUNK_COLUMNS = {from: 93, step: 316.4, width: 316}
const CHUNK_BANDS = [[180, 230], [500, 220], [820, 230], [1140, 230]]
const CHUNK_WIDTH = 48
const STRIP_WIDTH = 160
const WALL_WIDTH = 1024
const SHEET_WIDE = 2720
const SHEET_TALL = 1530
const DIVE_WIDE = 3061
const DIVE_TALL = 1312
const DIVE_FRAMES = 6
const PLAYER_WIDTH = 300
const DIVE_TAKES = [{sheet: 'r17-racer-dive-2', frames: [0, 1, 2, 3, 4]},
  {sheet: 'r17-racer-dive-1', frames: [5]}]

const buildRacerEffects = (raw, changed) => {
  const cuts = [...puffs(raw), ...chunks(raw), ...strips(raw), ...walls(raw), ...dives(raw),
    ...racerShieldCuts(raw)]
  SIZES.forEach(size => writeSize(cuts, size, changed))
}

const puffs = raw => PUFF_KINDS.flatMap((kind, row) =>
  rowCells(raw, 'r16-racer-dust-1', {band: PUFF_BANDS[row], columns: PUFF_COLUMNS,
    count: PUFF_FRAMES}).map((image, frame) => ({name: `puff-${kind}-${frame + 1}`, image,
      width: PUFF_WIDTH, shared: true})))

const chunks = raw => CHUNK_KINDS.flatMap((kind, row) =>
  rowCells(raw, 'r16-racer-debris-1', {band: CHUNK_BANDS[row], columns: CHUNK_COLUMNS,
    count: CHUNKS_A_KIND}).map((image, i) => ({name: `chunk-${kind}-${i + 1}`, image,
    width: CHUNK_WIDTH})))

const strips = raw => ['sand', 'ice'].map((kind, column) => {
  const half = SHEET_WIDE / 2
  const image = trim(keyed(raw, 'r16-racer-patch-strips-1', [column * half, 0, half, SHEET_TALL]),
    true)
  return {name: `strip-${kind}`, image, width: STRIP_WIDTH}
})

const walls = raw => ['earth', 'rock'].map(kind => {
  const image = readRgba(join(raw, `r16-racer-pit-${kind}-1.png`))
  return {name: `wall-${kind}`, image: crop(image, 0, 0, image.w, image.h), width: WALL_WIDTH}
})

const dives = raw => DIVE_TAKES.flatMap(({sheet, frames}) => {
  const cell = Math.floor(DIVE_WIDE / DIVE_FRAMES)
  const cut = frame => trim(clearOfEdges(keyed(raw, sheet, [frame * cell, 0, cell, DIVE_TALL]),
    `${sheet} ${frame + 1}`), true)
  const level = cut(0)
  return frames.map(frame => {
    const image = cut(frame)
    return {name: `dive-${frame + 1}`, image,
      width: Math.round(PLAYER_WIDTH * image.w / level.w)}
  })
})

const rowCells = (raw, sheet, {band: [top, height], columns: {from, step, width}, count}) =>
  Array.from({length: count}, (_, column) => {
    const box = [Math.round(from + step * column), top, width, height]
    return trim(clearOfEdges(keyed(raw, sheet, box), `${sheet} ${top} ${column + 1}`), true)
  })

const sharedScale = cuts => {
  const widest = Math.max(...cuts.filter(cut => cut.shared).map(cut => cut.image.w))
  return cut => cut.shared ? Math.round(cut.width * cut.image.w / widest) : cut.width
}

const keepOthers = (file, changed, layers) => {
  if (!changed) return layers
  const old = new Map(readCells(join(ART, 'sprites', `${file}.jpg`)).map(cell => [cell.name, cell]))
  return layers.map(layer => new RegExp(changed).test(layer.name) ? layer : old.get(layer.name))
}

const writeSize = (cuts, {name, scale}, changed) => {
  const file = `racer-${name}-effects`
  const widthOf = sharedScale(cuts)
  const layers = keepOthers(file, changed, cuts.map(cut => ({name: cut.name,
    image: resized(cut.image, Math.max(1, Math.round(widthOf(cut) * scale)))})))
  const work = mkdtempSync(join(tmpdir(), 'racer-effects-'))
  const placed = writeAtlas({layers: layers.map(({image}) => image), shelfWidth: SHELF_WIDTH,
    quality: QUALITY, work, name: file, outFile: join(ART, 'sprites', `${file}.jpg`)})
  const lines = layers.map(({name: cell, image}, i) =>
    `${cell} ${placed.places[i].x} ${placed.places[i].y} ${image.w} ${image.h}`)
  const text = `alpha ${placed.alphaTop}\n${lines.join('\n')}\n`
  writeFileSync(join(ART, 'sprites', `${file}.txt`), text)
  rmSync(work, {recursive: true})
}

buildRacerEffects(...process.argv.slice(2))
