import {mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {basename, join} from 'node:path'
import {readCells, readRgba, writeAtlas} from './atlas.mjs'

const QUALITY = 90

const appendAtlasCells = ({atlasFile, shelfWidth, additions}) => {
  const listFile = atlasFile.replace(/\.jpg$/, '.txt')
  const cells = readCells(atlasFile)
  const layers = [...cells.map(({image}) => image), ...additions.map(({file}) => readRgba(file))]
  const names = [...cells.map(({name}) => name), ...additions.map(({name}) => name)]
  const work = mkdtempSync(join(tmpdir(), 'append-atlas-'))
  const written = writeAtlas({layers, shelfWidth, quality: QUALITY, work,
    name: basename(atlasFile, '.jpg'), outFile: atlasFile})
  rmSync(work, {recursive: true})
  const lines = [`alpha ${written.alphaTop}`, ...written.places
    .map(({x, y}, i) => `${names[i]} ${x} ${y} ${layers[i].w} ${layers[i].h}`)]
  writeFileSync(listFile, `${lines.join('\n')}\n`)
}

const parseAddition = argument => {
  const [name, file] = argument.split('=')
  return {name, file}
}

const [atlasFile, shelfWidth, ...additions] = process.argv.slice(2)
if (!atlasFile || !Number(shelfWidth) || !additions.length) {
  throw new Error('Usage: node ui/art/append-atlas-cells.mjs <atlas jpg> <shelf width> ' +
    '<name=cell png>...')
}
appendAtlasCells({atlasFile, shelfWidth: Number(shelfWidth),
  additions: additions.map(parseAddition)})
