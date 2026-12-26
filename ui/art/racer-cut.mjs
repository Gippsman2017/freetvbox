import {execFileSync} from 'node:child_process'
import {join} from 'node:path'

const HALF_OPAQUE = 128
const KEY_FILTER = 'format=rgba,colorkey=0xFF00FF:0.30:0.12,format=rgba,' +
  "geq=r='r(X,Y)-max(0,min(r(X,Y),b(X,Y))-g(X,Y))':g='g(X,Y)':" +
  "b='b(X,Y)-max(0,min(r(X,Y),b(X,Y))-g(X,Y))':a='alpha(X,Y)'"

export const keyed = (raw, sheet, [x, y, w, h]) => {
  const [even, tall] = [w - w % 2, h - h % 2]
  const rgba = execFileSync('ffmpeg', ['-v', 'error', '-i', join(raw, `${sheet}.png`), '-vf',
    `crop=${even}:${tall}:${x}:${y},${KEY_FILTER}`, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
  {maxBuffer: 1 << 28})
  return {rgba, w: even, h: tall}
}

export const clearOfEdges = (image, name) => {
  const {rgba, w, h} = image
  const cut = (x, y) => rgba[(y * w + x) * 4 + 3] >= HALF_OPAQUE
  const rows = Array.from({length: h}, (_, y) => cut(0, y) || cut(w - 1, y))
  const columns = Array.from({length: w}, (_, x) => cut(x, 0) || cut(x, h - 1))
  const crossed = [...rows, ...columns].filter(Boolean).length
  if (crossed) throw new Error(`The cut of ${name} goes through its art in ${crossed} places.`)
  return image
}

export const trim = (image, rows) => {
  const solid = (x, y) => image.rgba[(y * image.w + x) * 4 + 3] > 16
  let [x0, x1, y0, y1] = [image.w, -1, rows ? image.h : 0, rows ? -1 : image.h - 1]
  for (let y = 0; y < image.h; y++) {
    for (let x = 0; x < image.w; x++) {
      if (!solid(x, y)) continue
      x0 = Math.min(x0, x)
      x1 = Math.max(x1, x)
      if (rows) y0 = Math.min(y0, y)
      if (rows) y1 = Math.max(y1, y)
    }
  }
  return crop(image, x0, y0, x1 - x0 + 1, y1 - y0 + 1)
}

export const crop = (image, x, y, w, h) => {
  const rgba = Buffer.alloc(w * h * 4)
  for (let row = 0; row < h; row++) {
    const from = ((y + row) * image.w + x) * 4
    image.rgba.copy(rgba, row * w * 4, from, from + w * 4)
  }
  return {rgba, w, h}
}

export const resized = (image, width) => {
  const height = Math.max(1, Math.round(image.h * width / image.w))
  const scaled = execFileSync('ffmpeg', ['-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s',
    `${image.w}x${image.h}`, '-i', '-', '-vf', `scale=${width}:${height}:flags=lanczos`, '-f',
    'rawvideo', '-pix_fmt', 'rgba', '-'], {input: premultiplied(image.rgba), maxBuffer: 1 << 28})
  return {rgba: straight(scaled), w: width, h: height}
}

export const premultiplied = rgba => {
  const out = Buffer.from(rgba)
  for (let i = 0; i < out.length; i += 4) {
    for (let c = 0; c < 3; c++) out[i + c] = Math.round(out[i + c] * out[i + 3] / 255)
  }
  return out
}

export const straight = rgba => {
  const out = Buffer.from(rgba)
  for (let i = 0; i < out.length; i += 4) {
    const alpha = out[i + 3]
    for (let c = 0; c < 3; c++) {
      out[i + c] = alpha ? Math.min(255, Math.round(out[i + c] * 255 / alpha)) : 0
    }
  }
  return out
}
