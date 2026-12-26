import {execFileSync} from 'node:child_process'

const FONT = new URL('../fonts/Figtree-ExtraBold.ttf', import.meta.url).pathname
const GEARS = [1, 2, 3, 4, 5]
const DIGIT_SHARE = 0.47
const FACE_MIDDLE = 0.5
const EDGE_SHARE = 0.02
const CAPITAL_PER_EM = 0.7
const FILL_TOP = [46, 24, 2]
const FILL_BOTTOM = [74, 42, 6]
const SHADED_EDGE = [18, 8, 0]
const LIT_EDGE = [255, 240, 176]

export const engravedKeys = (key, width) => GEARS.map(gear => ({name: `gear-now-${gear}`,
  image: engraved(key, gear), widths: [width]}))

const engraved = (key, gear) => {
  const image = {...key, rgba: Buffer.from(key.rgba)}
  const tall = key.h * DIGIT_SHARE
  const edge = Math.round(key.h * EDGE_SHARE)
  const covers = digitCover(gear, tall)
  const [left, top] = [Math.round(key.w / 2), Math.round(key.h * FACE_MIDDLE)]
  const reach = Math.round(tall)
  for (let y = -reach; y <= reach; y++) {
    for (let x = -reach; x <= reach; x++) {
      const at = ((top + y) * key.w + left + x) * 4
      const inside = covers(x, y)
      const steps = Array.from({length: edge}, (_, i) => i + 1)
      const beside = steps.flatMap(step => [covers(x - step, y - step), covers(x, y - step)])
      blend(image.rgba, at, LIT_EDGE, Math.max(...beside) * (1 - inside) * 0.8)
      blend(image.rgba, at, fillAt(y / tall + 0.5), inside)
      blend(image.rgba, at, SHADED_EDGE, inside * (1 - Math.min(...beside)) * 0.75)
    }
  }
  return image
}

const digitCover = (digit, tall) => {
  const size = Math.round(tall / CAPITAL_PER_EM)
  const side = 2 * size
  const cover = execFileSync('ffmpeg', ['-v', 'error', '-f', 'lavfi', '-i',
    `color=black:s=${side}x${side}`, '-vf', `format=gray,drawtext=fontfile=${FONT}:` +
    `text='${digit}':fontsize=${size}:fontcolor=white:x=(w-tw)/2:y=${Math.round(size / 2)}`,
    '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'gray', '-'], {maxBuffer: 1 << 28})
  const middle = middleOf(cover, side)
  return (x, y) => {
    const [column, row] = [Math.round(middle.x + x), Math.round(middle.y + y)]
    if (column < 0 || row < 0 || column >= side || row >= side) return 0
    return cover[row * side + column] / 255
  }
}

const middleOf = (cover, side) => {
  let [x0, x1, y0, y1] = [side, -1, side, -1]
  cover.forEach((value, i) => {
    if (value < 128) return
    const [x, y] = [i % side, Math.floor(i / side)]
    x0 = Math.min(x0, x)
    x1 = Math.max(x1, x)
    y0 = Math.min(y0, y)
    y1 = Math.max(y1, y)
  })
  return {x: (x0 + x1) / 2, y: (y0 + y1) / 2}
}

const fillAt = down => {
  const share = Math.max(0, Math.min(1, down))
  return FILL_TOP.map((value, c) => value + (FILL_BOTTOM[c] - value) * share)
}

const blend = (rgba, at, colour, share) => {
  if (share <= 0) return
  for (let c = 0; c < 3; c++) {
    rgba[at + c] = Math.round(rgba[at + c] * (1 - share) + colour[c] * share)
  }
}
