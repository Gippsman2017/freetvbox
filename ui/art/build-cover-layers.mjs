import {copyFileSync, mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readRgba, writeAtlas} from './atlas.mjs'

const GAMES = [['snake', 'snake'], ['tennis', 'tennis'], ['bricks', 'bricks'],
  ['runner', 'runner'], ['golf', 'minigolf'], ['racer', 'racer']]
const CELLS = ['hero', 'logo', 'sprite1', 'sprite2', 'sprite3']
const SHELF_WIDTH = 1024
const LAYER_QUALITY = 90
const OUT = new URL('covers/', import.meta.url).pathname

const buildCoverLayers = source => {
  const work = mkdtempSync(join(tmpdir(), 'cover-layers-'))
  const lines = GAMES.map(([game, asset]) => buildGame({game, asset, source, work}))
  writeFileSync(join(OUT, 'layers.txt'), `${lines.flat().join('\n')}\n`)
  rmSync(work, {recursive: true})
}

const buildGame = ({game, asset, source, work}) => {
  copyFileSync(join(source, `${asset}-plate.jpg`), join(OUT, `${game}-plate.jpg`))
  const layers = CELLS.map(cell => readRgba(join(source, `${asset}-${cell}.png`)))
  const {places, alphaTop} = writeAtlas({layers, shelfWidth: SHELF_WIDTH, quality: LAYER_QUALITY,
    work, name: `${game}-layers`, outFile: join(OUT, `${game}-layers.jpg`)})
  return [`${game} alpha ${alphaTop}`,
    ...places.map(({x, y}, i) => `${game} ${CELLS[i]} ${x} ${y} ${layers[i].w} ${layers[i].h}`)]
}

const [source] = process.argv.slice(2)
if (!source) throw new Error('Usage: node ui/art/build-cover-layers.mjs <layers directory>')
buildCoverLayers(source)
