import {mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {writeAtlas} from './atlas.mjs'
import {clearOfEdges, keyed, resized, trim} from './racer-cut.mjs'

const SHELF_WIDTH = 1024
const QUALITY = 90
const ART = new URL('.', import.meta.url).pathname
const SIZES = [{name: '1080', scale: 1}, {name: '720', scale: 2 / 3}]
const FRAMES = 3
const EDITS = [
  {name: 'car-blue', sheet: 'r22-racer-hit-blue', centre: 1028, ground: 1668, wholeWidth: 1332,
    drawnWidth: 300, top: 548, halfWidths: [756, 858, 670]},
  {name: 'car-orange', sheet: 'r22-racer-hit-orange', centre: 1028, ground: 1688,
    wholeWidth: 1415, drawnWidth: 300, top: 510, halfWidths: [830, 838, 764]},
  {name: 'log', sheet: 'r22-racer-hit-log', centre: 1028, ground: 1302, wholeWidth: 934,
    drawnWidth: 300, top: 748, halfWidths: [472, 516, 516]},
]
const CONES = {name: 'cone', sheet: 'r22-racer-hit-cones-1', wholeWidth: 538, drawnWidth: 80,
  boxes: [[140, 440, 680, 740], [980, 360, 680, 720], [1800, 640, 780, 520]]}
const PARTS = {sheet: 'r22-racer-car-parts-1', columns: 4, rows: 4, cell: [680, 382], longest: 48}

const buildRacerDamage = raw => {
  const cuts = [...EDITS.flatMap(edit => cutEdits(raw, edit)), ...cutCones(raw), ...cutParts(raw)]
  SIZES.forEach(size => writeSize(cuts, size))
}

const cutEdits = (raw, {name, sheet, centre, ground, wholeWidth, drawnWidth, top, halfWidths}) =>
  Array.from({length: FRAMES}, (_, i) => {
    const half = halfWidths[i]
    const box = [centre - half, top, half * 2, ground - top]
    const cell = `${name}-hit-${i + 1}`
    const image = headroomCut(clearOfEdges(keyed(raw, `${sheet}-${i + 1}`, box), cell))
    return {name: cell, image, width: image.w * drawnWidth / wholeWidth}
  })

const cutCones = (raw, {name, sheet, wholeWidth, drawnWidth, boxes} = CONES) =>
  boxes.map((box, i) => {
    const cell = `${name}-hit-${i + 1}`
    const image = trim(clearOfEdges(keyed(raw, sheet, box), cell), true)
    return {name: cell, image, width: image.w * drawnWidth / wholeWidth}
  })

const cutParts = (raw, {sheet, columns, rows, cell: [w, h], longest} = PARTS) =>
  Array.from({length: columns * rows}, (_, i) => {
    const name = `part-${i + 1}`
    const box = [i % columns * w, Math.floor(i / columns) * h, w, h]
    const image = trim(clearOfEdges(keyed(raw, sheet, box), name), true)
    return {name, image, width: image.w * longest / Math.max(image.w, image.h)}
  })

const headroomCut = ({rgba, w, h}) => {
  const first = rgba.findIndex((value, i) => i % 4 === 3 && value > 16)
  const top = Math.floor(first / 4 / w)
  return {rgba: rgba.subarray(top * w * 4), w, h: h - top}
}

const writeSize = (cuts, {name, scale}) => {
  const layers = cuts.map(cut => ({name: cut.name,
    image: resized(cut.image, Math.round(cut.width * scale))}))
  const work = mkdtempSync(join(tmpdir(), 'racer-damage-'))
  const file = `racer-${name}-damage`
  const placed = writeAtlas({layers: layers.map(({image}) => image), shelfWidth: SHELF_WIDTH,
    quality: QUALITY, work, name: file, outFile: join(ART, 'sprites', `${file}.jpg`)})
  const lines = layers.map(({name: cell, image}, i) =>
    `${cell} ${placed.places[i].x} ${placed.places[i].y} ${image.w} ${image.h}`)
  writeFileSync(join(ART, 'sprites', `${file}.txt`),
    `alpha ${placed.alphaTop}\n${lines.join('\n')}\n`)
  rmSync(work, {recursive: true})
}

buildRacerDamage(process.argv[2])
