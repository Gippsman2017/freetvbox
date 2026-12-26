import {execFileSync} from 'node:child_process'
import {readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'

const GRID = 16
const ALPHA_FLOOR = 4
const ALPHA_CEILING = 251

export const writeAtlas = ({layers, shelfWidth, quality, work, name, outFile}) => {
  const {places, width, height} = pack(layers, shelfWidth)
  const atlas = Buffer.alloc(width * height * 2 * 3)
  layers.forEach((layer, i) => drawCell({atlas, width, height, layer, place: places[i]}))
  const ppm = join(work, `${name}.ppm`)
  writeFileSync(ppm, Buffer.concat([Buffer.from(`P6\n${width} ${height * 2}\n255\n`), atlas]))
  execFileSync('cjpeg', ['-quality', String(quality), '-optimize', '-outfile', outFile, ppm])
  return {places, alphaTop: height}
}

export const readRgba = file => {
  const [w, h] = execFileSync('ffprobe', ['-v', 'error', '-show_entries', 'stream=width,height',
    '-of', 'csv=p=0', file]).toString().trim().split(',').map(Number)
  const rgba = execFileSync('ffmpeg', ['-v', 'error', '-i', file, '-f', 'rawvideo', '-pix_fmt',
    'rgba', '-'], {maxBuffer: 1 << 28})
  return {rgba, w, h}
}

export const readCells = atlasFile => {
  const {alphaTop, cells} = parseList(readFileSync(atlasFile.replace(/\.jpg$/, '.txt'), 'utf8'))
  const atlas = readRgba(atlasFile)
  return cells.map(cell => ({name: cell.name, image: recoveredCell({atlas, alphaTop, cell})}))
}

const parseList = text => {
  const [alphaLine, ...cellLines] = text.trim().split('\n')
  const cells = cellLines.map(line => {
    const [name, x, y, w, h] = line.split(' ')
    return {name, x: Number(x), y: Number(y), w: Number(w), h: Number(h)}
  })
  return {alphaTop: Number(alphaLine.split(' ')[1]), cells}
}

const recoveredCell = ({atlas, alphaTop, cell: {x, y, w, h}}) => {
  const rgba = Buffer.alloc(w * h * 4)
  for (let row = 0; row < h; row++) {
    for (let column = 0; column < w; column++) {
      const colourAt = ((y + row) * atlas.w + x + column) * 4
      const alphaAt = ((y + alphaTop + row) * atlas.w + x + column) * 4
      const at = (row * w + column) * 4
      atlas.rgba.copy(rgba, at, colourAt, colourAt + 3)
      rgba[at + 3] = cleanAlpha(atlas.rgba[alphaAt + 1])
    }
  }
  return {rgba, w, h}
}

const cleanAlpha = alpha => {
  if (alpha <= ALPHA_FLOOR) return 0
  if (alpha >= ALPHA_CEILING) return 255
  return alpha
}

const pack = (layers, shelfWidth) => {
  const places = []
  let x = 0
  let y = 0
  let shelf = 0
  layers.forEach(({w, h}) => {
    if (x && x + w > shelfWidth) {
      x = 0
      y += shelf
      shelf = 0
    }
    places.push({x, y})
    x += roundUp(w)
    shelf = Math.max(shelf, roundUp(h))
  })
  const width = roundUp(Math.max(shelfWidth, ...layers.map(({w}) => w)))
  return {places, width, height: y + shelf}
}

const drawCell = ({atlas, width, height, layer, place}) => {
  const colour = bleed(layer)
  const rows = Math.min(roundUp(layer.h), height - place.y)
  const columns = Math.min(roundUp(layer.w), width - place.x)
  for (let row = 0; row < rows; row++) {
    for (let column = 0; column < columns; column++) {
      const from = (Math.min(row, layer.h - 1) * layer.w + Math.min(column, layer.w - 1)) * 4
      const at = ((place.y + row) * width + place.x + column) * 3
      const alphaAt = at + height * width * 3
      atlas[at] = colour[from]
      atlas[at + 1] = colour[from + 1]
      atlas[at + 2] = colour[from + 2]
      atlas.fill(layer.rgba[from + 3], alphaAt, alphaAt + 3)
    }
  }
}

const bleed = ({rgba, w, h}) => {
  const colour = Buffer.from(rgba)
  let known = Uint8Array.from({length: w * h}, (_, i) => rgba[i * 4 + 3] > 0 ? 1 : 0)
  for (let pass = 0; pass < Math.max(w, h) && known.includes(0); pass++) {
    known = growKnown({colour, known, w, h})
  }
  return colour
}

const growKnown = ({colour, known, w, h}) => {
  const next = Uint8Array.from(known)
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      if (known[y * w + x]) continue
      const sum = [0, 0, 0, 0]
      neighbours(x, y, w, h).forEach(i => {
        if (!known[i]) return
        for (let c = 0; c < 3; c++) sum[c] += colour[i * 4 + c]
        sum[3]++
      })
      if (!sum[3]) continue
      for (let c = 0; c < 3; c++) colour[(y * w + x) * 4 + c] = Math.round(sum[c] / sum[3])
      next[y * w + x] = 1
    }
  }
  return next
}

const neighbours = (x, y, w, h) => [[-1, 0], [1, 0], [0, -1], [0, 1]]
  .map(([dx, dy]) => [x + dx, y + dy])
  .filter(([nx, ny]) => nx >= 0 && ny >= 0 && nx < w && ny < h)
  .map(([nx, ny]) => ny * w + nx)

const roundUp = n => Math.ceil(n / GRID) * GRID
