import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readRgba, writeAtlas} from './atlas.mjs'

const SHELF_WIDTH = 512
const SPRITE_QUALITY = 90
const ART = new URL('.', import.meta.url).pathname
const LAND_PROPS = {
  coast: ['post', 'palm'],
  desert: ['cactus', 'cactus-small'],
  forest: ['pine', 'pine-small'],
  city: ['office', 'tower', 'skyscraper', 'office-night', 'tower-night', 'skyscraper-night'],
  snow: ['snow-pine', 'snow-pole'],
}

const splitRacerAtlas = ({source, size}) => {
  const atlas = readRgba(join(source, size, 'sprites', 'racer.jpg'))
  const {alphaTop, cells} = readCells(join(source, size, 'sprites', 'racer.txt'))
  const work = mkdtempSync(join(tmpdir(), 'racer-atlas-'))
  Object.entries(LAND_PROPS).forEach(([land, props]) => {
    const chosen = cells.filter(cell => props.includes(propOf(cell.name)))
    const layers = chosen.map(cell => cutLayer({atlas, alphaTop, cell}))
    const name = `racer-${size}-${land}`
    const placed = writeAtlas({layers, shelfWidth: SHELF_WIDTH, quality: SPRITE_QUALITY, work, name,
      outFile: join(ART, 'sprites', `${name}.jpg`)})
    const lines = chosen.map((cell, i) => {
      const {x, y} = placed.places[i]
      return `${cell.name} ${x} ${y} ${cell.w} ${cell.h}`
    })
    const text = `alpha ${placed.alphaTop}\n${lines.join('\n')}\n`
    writeFileSync(join(ART, 'sprites', `${name}.txt`), text)
  })
  rmSync(work, {recursive: true})
}

const readCells = file => {
  const lines = readFileSync(file, 'utf8').trim().split('\n')
  const alphaTop = Number(lines[0].split(' ')[1])
  const cells = lines.slice(1).map(line => {
    const [name, x, y, w, h] = line.split(' ')
    return {name, x: Number(x), y: Number(y), w: Number(w), h: Number(h)}
  })
  return {alphaTop, cells}
}

const propOf = name => name.replace(/-\d+$/, '')

const cutLayer = ({atlas, alphaTop, cell}) => {
  const rgba = Buffer.alloc(cell.w * cell.h * 4)
  for (let row = 0; row < cell.h; row++) {
    for (let column = 0; column < cell.w; column++) {
      const from = ((cell.y + row) * atlas.w + cell.x + column) * 4
      const alpha = from + alphaTop * atlas.w * 4
      const at = (row * cell.w + column) * 4
      atlas.rgba.copy(rgba, at, from, from + 3)
      rgba[at + 3] = atlas.rgba[alpha]
    }
  }
  return {rgba, w: cell.w, h: cell.h}
}

const [source, ...sizes] = process.argv.slice(2)
sizes.forEach(size => splitRacerAtlas({source, size}))
