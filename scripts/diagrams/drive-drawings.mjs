import { mkdirSync, writeFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const OUT = process.argv[2] ?? fileURLToPath(new URL('../../docs/public/diagrams/', import.meta.url))
const WIDTH = 640
const FONTS = "Inter, -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif"

const themes = {
  dark: {
    page: '#0b1117', case: '#141c24', part: '#26323e', edge: '#4a5866', line: '#83919f',
    text: '#a9b4be', blue: '#3ba4ff', orange: '#f28c28', yellow: '#f5c542', tip: '#0b1117'
  },
  light: {
    page: '#ffffff', case: '#f1f4f7', part: '#d9e0e7', edge: '#9aa7b3', line: '#0b1117',
    text: '#46525e', blue: '#1a87e6', orange: '#e07a14', yellow: '#e8b800', tip: '#ffffff'
  }
}

const writeDrawings = () => {
  mkdirSync(OUT, { recursive: true })
  Object.entries(drawings).forEach(([name, { height, draw }]) => {
    Object.entries(themes).forEach(([themeName, theme]) => {
      writeFileSync(`${OUT}/${name}-${themeName}.svg`, svg({ height, body: draw(theme) }))
    })
  })
}

const drawBase = (t) => [
  group({ x: 44, y: 50, body: slidBase(t) }),
  group({ x: 384, y: 92, body: loosePanels(t) }),
  number({ x: 10, y: 56, value: 1, t }),
  number({ x: 350, y: 56, value: 2, t }),
  word({ x: 174, y: 354, value: 'Front', t }),
  word({ x: 489, y: 354, value: 'Front', t })
].join('')

const slidBase = (t) => [
  box({ x: 0, y: 0, w: 260, h: 270, r: 12, fill: t.case, stroke: t.line, sw: 7 }),
  ...[56, 126, 196].map((x) => box({ x, y: 243, w: 14, h: 12, r: 3, fill: t.edge })),
  box({ x: 10, y: -14, w: 240, h: 246, r: 8, fill: t.part, stroke: t.line, sw: 5 }),
  ...[166, 178, 190].map((y) => line({ d: `M34 ${y}H226`, stroke: t.edge, sw: 5 })),
  ...[[34, 12], [226, 12], [34, 212], [226, 212]].map(([x, y]) => dot({ x, y, r: 8, fill: t.edge })),
  arrow({ from: [130, 142], to: [130, 34], t })
].join('')

const loosePanels = (t) => [
  box({ x: 25, y: 0, w: 160, h: 170, r: 8, fill: t.case, stroke: t.line, sw: 6 }),
  box({ x: 35, y: 105, w: 140, h: 36, r: 4, fill: t.part }),
  ...[114, 123, 132].map((y) => line({ d: `M44 ${y}H166`, stroke: t.edge, sw: 4 })),
  box({ x: -30, y: 0, w: 14, h: 170, r: 4, fill: t.blue }),
  box({ x: 226, y: 0, w: 14, h: 170, r: 4, fill: t.blue }),
  box({ x: 226, y: 34, w: 14, h: 20, r: 2, fill: t.page }),
  box({ x: 25, y: 214, w: 160, h: 14, r: 4, fill: t.blue }),
  arrow({ from: [46, 72], to: [-6, 72], t, small: true }),
  arrow({ from: [164, 72], to: [216, 72], t, small: true }),
  arrow({ from: [105, 154], to: [105, 206], t, small: true })
].join('')

const drawCaseScrews = (t) => {
  const at = placer({ left: 130, top: 26, size: 380, span: 1000 })
  return [
    box({ x: 130, y: 26, w: 380, h: 380, r: 14, fill: t.case, stroke: t.line, sw: 7 }),
    box({ ...at.area(65, 612, 894, 223), r: 6, fill: t.part }),
    ...range(4).map((i) => line({
      d: `M${at.x(105)} ${at.y(655 + i * 46)}H${at.x(919)}`, stroke: t.edge, sw: 6
    })),
    box({ ...at.area(352, 343, 160, 160), r: 8, fill: t.yellow }),
    ...[[64, 130], [936, 130], [72, 920], [928, 920], [432, 423]].map(([x, y]) =>
      screw({ x: at.x(x), y: at.y(y), t, r: 16 })),
    word({ x: 320, y: 440, value: 'Front', t })
  ].join('')
}

const drawCage = (t) => {
  const at = placer(OPEN_CASE)
  return [
    openCase({ at, t }),
    box({ ...at.area(180, 720, 770, 60), r: 3, fill: t.part, stroke: t.line, sw: 3 }),
    box({ ...at.area(275, 1335, 510, 56), r: 3, fill: t.part, stroke: t.line, sw: 3 }),
    box({ ...at.area(160, 770, 824, 572), r: 6, fill: t.part, stroke: t.line, sw: 6 }),
    ...range(6).flatMap((row) => range(9).map((column) =>
      dot({ x: at.x(244 + column * 82), y: at.y(850 + row * 82), r: 5.5, fill: t.page }))),
    ...CAGE_SCREWS.map(([x, y]) => screw({ x: at.x(x), y: at.y(y), t, r: 11 })),
    words(t)
  ].join('')
}

const drawLift = (t) => {
  const at = placer(OPEN_CASE)
  return [
    openCase({ at, t }),
    box({ ...at.area(120, 822, 72, 262), r: 4, fill: t.yellow }),
    group({ x: at.length(76), y: 0, body: driveOnTray({ at, t }) }),
    arrow({ from: [at.x(480), at.y(1058)], to: [at.x(850), at.y(1058)], t }),
    words(t)
  ].join('')
}

const driveOnTray = ({ at, t }) => [
  box({ ...at.area(180, 720, 770, 70), r: 3, fill: t.part, stroke: t.line, sw: 3 }),
  box({ ...at.area(275, 1318, 510, 70), r: 3, fill: t.part, stroke: t.line, sw: 3 }),
  ...TRAY_HOLES.map(([x, y]) => dot({ x: at.x(x), y: at.y(y), r: 4, fill: t.page })),
  box({ ...at.area(170, 784, 800, 548), r: 8, fill: t.blue })
].join('')

const drawTray = (t) => {
  const at = placer({ left: 70, top: 66, size: 500, span: 1000 })
  return [
    box({ ...at.area(137, -49, 623, 60), r: 4, fill: t.part, stroke: t.line, sw: 4 }),
    box({ ...at.area(18, 684, 933, 77), r: 4, fill: t.part, stroke: t.line, sw: 4 }),
    ...[[286, -26], [720, -26], [110, 735], [841, 735]].map(([x, y]) =>
      box({ x: at.x(x) - 8, y: at.y(y) - 5, w: 16, h: 10, r: 5, fill: t.page })),
    box({ ...at.area(0, 0, 1000, 694), r: 8, fill: t.blue, stroke: t.line, sw: 7 }),
    box({ ...at.area(26, 26, 948, 642), r: 5, fill: t.part }),
    ...range(6).flatMap((row) => range(10).map((column) =>
      dot({ x: at.x(104 + column * 88), y: at.y(122 + row * 90), r: 7, fill: t.blue }))),
    ...[[278, 38], [582, 38], [278, 656], [582, 656]].map(([x, y]) =>
      screw({ x: at.x(x), y: at.y(y), t, r: 15 }))
  ].join('')
}

const openCase = ({ at, t }) => [
  box({ ...at.area(20, 80, 1400, 1395), r: 14, fill: t.case, stroke: t.line, sw: 7 }),
  box({ ...at.area(125, 130, 1203, 990), r: 5, fill: t.page, stroke: t.edge, sw: 3 }),
  box({ ...at.area(180, 270, 602, 433), r: 4, fill: t.part, stroke: t.edge, sw: 3 }),
  ...range(11).map((i) => line({
    d: `M${at.x(222 + i * 52)} ${at.y(290)}V${at.y(683)}`, stroke: t.edge, sw: 6
  })),
  box({ ...at.area(905, 275, 347, 340), r: 4, fill: t.part, stroke: t.edge, sw: 3 }),
  box({ ...at.area(1010, 743, 310, 169), r: 4, fill: t.part, stroke: t.edge, sw: 3 }),
  ...SOCKETS.map(([x, w]) => box({ ...at.area(x, 62, w, 110), r: 3, fill: t.edge })),
  box({ ...at.area(0, 415, 110, 80), r: 3, fill: t.edge }),
  box({ ...at.area(830, 1385, 410, 78), r: 3, fill: t.part, stroke: t.edge, sw: 3 }),
  ...[920, 1020, 1118].map((x) => dot({ x: at.x(x), y: at.y(1424), r: 5, fill: t.text }))
].join('')

const words = (t) => [
  word({ x: 320, y: 26, value: 'Back', t }),
  word({ x: 320, y: 512, value: 'Front', t })
].join('')

const placer = ({ left, top, size, span }) => {
  const scale = size / span
  const x = (value) => round(left + value * scale)
  const y = (value) => round(top + value * scale)
  const length = (value) => round(value * scale)
  const area = (ax, ay, w, h) => ({ x: x(ax), y: y(ay), w: length(w), h: length(h) })
  return { x, y, length, area }
}

const svg = ({ height, body }) => [
  `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${WIDTH} ${height}" `,
  `width="${WIDTH}" height="${height}" font-family="${FONTS}">${body}</svg>\n`
].join('')

const screw = ({ x, y, r, t }) => [
  dot({ x, y, r, fill: t.orange, stroke: t.tip, sw: 4 }),
  dot({ x, y, r: round(r * 0.32), fill: t.tip })
].join('')

const arrow = ({ from, to, t, small = false }) => {
  const [head, sw] = small ? [11, 7] : [20, 12]
  const [x, y] = to
  const [dx, dy] = [Math.sign(x - from[0]), Math.sign(y - from[1])]
  const sides = [1, -1].map((side) =>
    `${round(x - dx * head + dy * head * side)} ${round(y - dy * head + dx * head * side)}`)
  const d = `M${from.join(' ')}L${x} ${y}M${sides[0]}L${x} ${y}L${sides[1]}`
  return line({ d, stroke: t.tip, sw: sw + 7 }) + line({ d, stroke: t.orange, sw })
}

const number = ({ x, y, value, t }) =>
  label({ x, y, value, fill: t.text, size: 26, anchor: 'start' })

const word = ({ x, y, value, t }) => label({ x, y, value, fill: t.text, size: 24 })

const label = ({ x, y, value, fill, size, anchor = 'middle' }) => [
  `<text x="${x}" y="${y}" font-size="${size}" `,
  `font-weight="600" text-anchor="${anchor}" fill="${fill}">${value}</text>`
].join('')

const box = ({ x, y, w, h, r, fill, stroke, sw }) =>
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${fill}"${outline({ stroke, sw })}/>`

const dot = ({ x, y, r, fill, stroke, sw }) =>
  `<circle cx="${x}" cy="${y}" r="${r}" fill="${fill}"${outline({ stroke, sw })}/>`

const line = ({ d, stroke, sw }) => [
  `<path d="${d}" fill="none" stroke="${stroke}" stroke-width="${sw}" `,
  'stroke-linecap="round" stroke-linejoin="round"/>'
].join('')

const outline = ({ stroke, sw }) => stroke ? ` stroke="${stroke}" stroke-width="${sw}"` : ''

const group = ({ x, y, body }) => `<g transform="translate(${x} ${y})">${body}</g>`

const range = (count) => [...Array(count).keys()]

const round = (value) => Math.round(value * 10) / 10

const OPEN_CASE = { left: 100, top: 26, size: 440, span: 1440 }
const CAGE_SCREWS = [[258, 744], [858, 744], [396, 1366], [752, 1366], [128, 1102]]
const TRAY_HOLES = [[258, 746], [858, 746], [396, 1366], [752, 1366]]
const SOCKETS = [[170, 70], [340, 100], [555, 80], [750, 80], [940, 80], [1095, 70]]

const drawings = {
  'drive-base': { height: 372, draw: drawBase },
  'drive-case-screws': { height: 456, draw: drawCaseScrews },
  'drive-cage': { height: 526, draw: drawCage },
  'drive-lift': { height: 526, draw: drawLift },
  'drive-tray': { height: 470, draw: drawTray }
}

writeDrawings()
