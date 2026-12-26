import {mkdirSync, mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readRgba, writeAtlas} from './atlas.mjs'

const TITLES = ['game-over', 'you-win', 'round-over', 'new-best', 'hole-in-one',
  'eagle', 'birdie', 'par', 'bogey', 'well-played']
const SHELF_WIDTH = 1200
const TITLE_QUALITY = 90
const OUT = new URL('end-titles/', import.meta.url).pathname

const buildEndTitles = source => {
  const work = mkdtempSync(join(tmpdir(), 'end-titles-'))
  mkdirSync(OUT, {recursive: true})
  const layers = TITLES.map(title => readRgba(join(source, `${title}-1080.png`)))
  const {places, alphaTop} = writeAtlas({layers, shelfWidth: SHELF_WIDTH, quality: TITLE_QUALITY,
    work, name: 'titles', outFile: join(OUT, 'titles.jpg')})
  const lines = [`alpha ${alphaTop}`,
    ...places.map(({x, y}, i) => `${TITLES[i]} ${x} ${y} ${layers[i].w} ${layers[i].h}`)]
  writeFileSync(join(OUT, 'titles.txt'), `${lines.join('\n')}\n`)
  rmSync(work, {recursive: true})
}

const [source] = process.argv.slice(2)
if (!source) throw new Error('Usage: node ui/art/build-end-titles.mjs <titles directory>')
buildEndTitles(source)
