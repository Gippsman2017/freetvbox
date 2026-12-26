import {execFileSync, spawnSync} from 'node:child_process'
import {existsSync, mkdirSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'

const FONTS = new URL('../../ui/fonts/', import.meta.url).pathname
export const BOLD = join(FONTS, 'Figtree-Bold.ttf')
export const MEDIUM = join(FONTS, 'Figtree-Medium.ttf')
const MONO = '/System/Library/Fonts/Menlo.ttc'
export const COLOUR = {bg: '0x0b1117', surface: '0x141c24', text1: '0xf2f5f7', text2: '0xa9b4be', text4: '0x6a7682',
  record: '0xff5a5f', primary: '0x5ce1c6'}

export const LAYOUT = {
  tvOnly: {screen: {x: 192, y: 108, w: 1536, h: 864}},
  withPhone: {screen: {x: 128, y: 216, w: 1152, h: 648}, phone: {x: 1407, y: 103, w: 402, h: 874}},
}

const PHONE = {bezelX: 15, bezelY: 14, bodyRadius: 77, screenRadius: 62, scale: 3}
const TV_BEZEL = 14
const GLOW_LOOP_SECONDS = 30
const FPS = 25
const WALL = {lit: [31, 42, 54], shade: [15, 22, 30]}
const GLOWS = [
  {colour: '0x3ba4ff', at: [0.04, 0.3], swing: [70, 40], phase: 0},
  {colour: '0x5ce1c6', at: [0.86, 0.04], swing: [60, 45], phase: 1.7},
  {colour: '0xf28c28', at: [0.96, 0.96], swing: [80, 35], phase: 3.1},
  {colour: '0xf5c542', at: [0.24, 1.02], swing: [65, 40], phase: 4.6},
]
const GLOW_SIZE = 900
const STATUS_FONT = '/System/Library/Fonts/SFNS.ttf'
const STATUS_BAR = 54

export const buildStage = ({work}) => {
  const dir = join(work, 'stage')
  mkdirSync(dir, {recursive: true})
  const wall = join(dir, 'wall.png')
  if (!existsSync(wall)) drawWall({out: wall, screen: LAYOUT.tvOnly.screen})
  GLOWS.forEach((glow, i) => {
    const out = join(dir, `glow-${i}.png`)
    if (!existsSync(out)) drawGlow({out, colour: glow.colour})
  })
  for (const [name, layout] of Object.entries(LAYOUT)) {
    const front = join(dir, `front-${name}.png`)
    if (!existsSync(front)) drawFront({dir, out: front, layout})
    const backdrop = join(dir, `backdrop-${name}.mp4`)
    if (!existsSync(backdrop)) drawBackdrop({dir, wall, front, out: backdrop, screen: layout.screen})
  }
  const statusBar = join(dir, 'phone-status.png')
  if (!existsSync(statusBar)) drawPhoneStatus({dir, out: statusBar})
}

export const stageInput = ({work, phone, from}) => {
  const name = phone ? 'withPhone' : 'tvOnly'
  const offset = ((from % GLOW_LOOP_SECONDS) + GLOW_LOOP_SECONDS) % GLOW_LOOP_SECONDS
  return ['-stream_loop', '-1', '-ss', offset.toFixed(3), '-i', join(work, 'stage', `backdrop-${name}.mp4`)]
}

export const phoneScreen = ({work, dir = 'phone', file}) => {
  const out = join(work, 'stage', `display-${dir}-${file}`)
  if (existsSync(out)) return out
  const {w, h} = LAYOUT.withPhone.phone
  const big = {w: w * PHONE.scale, h: h * PHONE.scale}
  ffmpeg(['-i', join(work, dir, file), '-i', join(work, 'stage', 'phone-status.png'), '-f', 'lavfi', '-i',
    `color=white:s=${big.w}x${big.h}`, '-frames:v', '1', '-filter_complex',
    `[0:v]scale=${big.w}:${big.h}:flags=lanczos,format=rgba[s];[s][1:v]overlay=0:0[o];`
      + `[2:v]format=gray,${roundMask({...big, r: PHONE.screenRadius * PHONE.scale})}[m];`
      + `[o][m]alphamerge,scale=${w}:${h}:flags=lanczos`, out])
  return out
}

export const buildCard = ({work, name, card}) => {
  const dir = join(work, 'cards')
  mkdirSync(dir, {recursive: true})
  const out = join(dir, `${name}.png`)
  if (existsSync(out)) return out
  const filters = card.wordmark ? wordmarkCard({work, dir, card}) : textCard({dir, name, card})
  ffmpeg(['-f', 'lavfi', '-i', `color=${COLOUR.bg}:s=1920x1080`, ...filters.inputs, '-frames:v', '1',
    '-filter_complex', filters.graph, out])
  return out
}

const textCard = ({dir, name, card}) => {
  const titleSize = 92
  const lineSize = card.mono ? 46 : 52
  const lineStep = card.mono ? 74 : 82
  const block = titleSize + 70 + card.lines.length * lineStep
  const top = Math.round((1080 - block) / 2)
  const font = card.mono ? MONO : MEDIUM
  const colour = card.mono ? COLOUR.primary : COLOUR.text2
  const steps = [text({dir, id: `${name}-title`, value: card.title, font: BOLD, size: titleSize,
    colour: COLOUR.text1, y: top})]
  if (card.mono) {
    const panelY = top + titleSize + 40
    steps.push(`drawbox=x=170:y=${panelY}:w=1580:h=${card.lines.length * lineStep + 60}:color=${COLOUR.surface}:t=fill`)
  }
  card.lines.forEach((value, i) => {
    const y = top + titleSize + 70 + i * lineStep
    if (card.dot && value.endsWith('●')) {
      steps.push(...dotLine({dir, id: `${name}-${i}`, value: value.slice(0, -1).trimEnd(), size: lineSize, y}))
      return
    }
    steps.push(text({dir, id: `${name}-${i}`, value, font, size: lineSize, colour, y}))
  })
  return {inputs: [], graph: `[0:v]${steps.join(',')}`}
}

const dotLine = ({dir, id, value, size, y}) => {
  const gap = Math.round(size * 0.9)
  const dot = Math.round(size * 0.62)
  const width = measure({value, font: MEDIUM, size}) + gap + dot
  const left = Math.round((1920 - width) / 2)
  const dotX = left + width - dot
  const dotY = y + Math.round((size - dot) / 2) + 4
  return [
    text({dir, id, value, font: MEDIUM, size, colour: COLOUR.text2, y, x: left}),
    `drawbox=x=${dotX}:y=${dotY}:w=${dot}:h=${dot}:color=${COLOUR.record}:t=fill`,
  ].concat(roundCorners({x: dotX, y: dotY, size: dot}))
}

const roundCorners = ({x, y, size}) => {
  const r = size / 2
  const cx = x + r
  const cy = y + r
  return [`geq=r='if(between(X,${x},${x + size})*between(Y,${y},${y + size})*gt(hypot(X-${cx},Y-${cy}),${r}),11,r(X,Y))'`
    + `:g='if(between(X,${x},${x + size})*between(Y,${y},${y + size})*gt(hypot(X-${cx},Y-${cy}),${r}),17,g(X,Y))'`
    + `:b='if(between(X,${x},${x + size})*between(Y,${y},${y + size})*gt(hypot(X-${cx},Y-${cy}),${r}),23,b(X,Y))'`]
}

const wordmarkCard = ({work, dir, card}) => {
  const mark = join(work, 'intro', 'wordmark.png')
  if (!existsSync(mark)) throw new Error(`No ${mark}: crop it from the intro frames first`)
  const steps = card.lines.map((value, i) => text({dir, id: `end-${i}`, value,
    font: i === 0 ? MEDIUM : BOLD, size: i === 0 ? 54 : 58, colour: i === 0 ? COLOUR.text2 : COLOUR.text1,
    y: 600 + i * 92}))
  card.footnotes.forEach((value, i) => steps.push(text({dir, id: `end-footnote-${i}`, value, font: MEDIUM, size: 28,
    colour: COLOUR.text4, y: 950 + i * 44})))
  return {inputs: ['-i', mark], graph: `[0:v][1:v]overlay=(W-w)/2:330-h/2,${steps.join(',')}`}
}

const text = ({dir, id, value, font, size, colour, y, x}) => {
  const file = join(dir, `${id}.txt`)
  writeFileSync(file, value)
  return `drawtext=fontfile='${font}':textfile='${file}':fontsize=${size}:fontcolor=${colour}`
    + `:x=${x ?? '(w-text_w)/2'}:y=${y}`
}

export const measure = ({value, font, size}) => {
  const log = spawnSync('ffmpeg', ['-hide_banner', '-f', 'lavfi', '-i', 'color=black:s=1920x200', '-frames:v', '1',
    '-vf', `drawtext=fontfile='${font}':text='${value.replace(/'/g, '')}':fontsize=${size}:fontcolor=white:x=0:y=40,bbox`,
    '-f', 'null', '-']).stderr.toString()
  const right = log.match(/x2:(\d+)/)
  if (!right) throw new Error(`Could not measure "${value}"`)
  return Number(right[1]) + 1
}

const drawWall = ({out, screen}) => {
  const cx = screen.x + screen.w / 2
  const glow = `exp(-(pow((X-${cx})/1100,2)+pow((Y-160)/720,2)))`
  const channel = (i) => `${WALL.shade[i]}+${WALL.lit[i] - WALL.shade[i]}*${glow}`
  ffmpeg(['-f', 'lavfi', '-i', 'nullsrc=s=1920x1080', '-frames:v', '1', '-vf',
    `format=rgb24,geq=r='${channel(0)}':g='${channel(1)}':b='${channel(2)}'`, out])
}

const drawGlow = ({out, colour}) => {
  const c = GLOW_SIZE / 2
  ffmpeg(['-f', 'lavfi', '-i', `color=${colour}:s=${GLOW_SIZE}x${GLOW_SIZE},format=rgba`, '-frames:v', '1', '-vf',
    `geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='clip(130*exp(-(pow(X-${c},2)+pow(Y-${c},2))/${2 * 160 * 160})+random(1)*3-1.5,0,255)'`, out])
}

const drawBackdrop = ({dir, wall, front, out, screen}) => {
  const inputs = ['-loop', '1', '-framerate', String(FPS), '-i', wall]
  const steps = []
  let last = '0:v'
  GLOWS.forEach((glow, i) => {
    inputs.push('-loop', '1', '-framerate', String(FPS), '-i', join(dir, `glow-${i}.png`))
    const turn = `2*PI*t/${GLOW_LOOP_SECONDS}+${glow.phase}`
    const x = `${Math.round(screen.x + screen.w * glow.at[0] - GLOW_SIZE / 2)}+${glow.swing[0]}*sin(${turn})`
    const y = `${Math.round(screen.y + screen.h * glow.at[1] - GLOW_SIZE / 2)}+${glow.swing[1]}*sin(2*(${turn}))`
    steps.push(`[${last}][${i + 1}:v]overlay=x='${x}':y='${y}':format=auto[g${i}]`)
    last = `g${i}`
  })
  inputs.push('-loop', '1', '-framerate', String(FPS), '-i', front)
  steps.push(`[${last}][${GLOWS.length + 1}:v]overlay=0:0:format=auto,format=yuv420p[v]`)
  ffmpeg([...inputs, '-filter_complex', steps.join(';'), '-map', '[v]', '-t', String(GLOW_LOOP_SECONDS),
    '-r', String(FPS), '-c:v', 'libx264', '-preset', 'medium', '-crf', '14', out])
}

const drawFront = ({dir, out, layout}) => {
  const {screen, phone} = layout
  const pieces = [
    shadow({w: screen.w + 2 * TV_BEZEL - 40, h: screen.h, blur: 36, alpha: 170,
      x: screen.x - TV_BEZEL + 20, y: screen.y + 28}),
    roundRect({w: screen.w + 2 * TV_BEZEL, h: screen.h + 2 * TV_BEZEL, r: 12, colour: '0x1a2129',
      x: screen.x - TV_BEZEL, y: screen.y - TV_BEZEL}),
    roundRect({w: screen.w + 2 * TV_BEZEL - 2, h: screen.h + 2 * TV_BEZEL - 2, r: 11, colour: '0x05080b',
      x: screen.x - TV_BEZEL + 1, y: screen.y - TV_BEZEL + 1}),
  ]
  if (phone) pieces.push(...phoneBody(phone))
  const inputs = ['-f', 'lavfi', '-i', 'color=black@0:s=1920x1080,format=rgba']
  const steps = []
  let last = '0:v'
  pieces.forEach((piece, i) => {
    inputs.push('-f', 'lavfi', '-i', piece.source)
    steps.push(`[${last}][${i + 1}:v]overlay=${piece.x}:${piece.y}:format=auto[p${i}]`)
    last = `p${i}`
  })
  ffmpeg([...inputs, '-frames:v', '1', '-filter_complex', steps.join(';'), '-map', `[${last}]`, out])
}

const phoneBody = (phone) => {
  const x = phone.x - PHONE.bezelX
  const y = phone.y - PHONE.bezelY
  const w = phone.w + 2 * PHONE.bezelX
  const h = phone.h + 2 * PHONE.bezelY
  const r = PHONE.bodyRadius
  const button = ({side, top, length}) => roundRect({w: 5, h: length, r: 2, colour: '0x2c333c',
    x: side === 'left' ? x - 3 : x + w - 2, y: y + top})
  return [
    shadow({w, h, blur: 40, alpha: 140, x, y: y + 30}),
    button({side: 'left', top: 150, length: 30}),
    button({side: 'left', top: 215, length: 62}),
    button({side: 'left', top: 292, length: 62}),
    button({side: 'right', top: 250, length: 96}),
    roundRect({w, h, r, colour: '0x3a424c', x, y}),
    roundRect({w: w - 2, h: h - 2, r: r - 1, colour: '0x1d232a', x: x + 1, y: y + 1}),
    roundRect({w: phone.w + 8, h: phone.h + 8, r: PHONE.screenRadius + 4, colour: '0x0a0c0f',
      x: phone.x - 4, y: phone.y - 4}),
  ]
}

const drawPhoneStatus = ({dir, out}) => {
  const k = PHONE.scale
  const {w, h} = LAYOUT.withPhone.phone
  const ear = 138
  const time = join(dir, 'phone-time.txt')
  writeFileSync(time, '7:32')
  const left = ear + (w - 2 * ear) + (ear - 75) / 2
  const bars = [[0, 8, 4], [5, 5.5, 6.5], [10, 3, 9], [15, 0, 12]]
  const rects = [
    ...bars.map(([x, y, height]) => ({x: left + x, y: 23 + y, w: 3.2, h: height, a: 1})),
    {x: left + 48, y: 22.5, w: 23, h: 1, a: 0.4},
    {x: left + 48, y: 33.5, w: 23, h: 1, a: 0.4},
    {x: left + 48, y: 23.5, w: 1, h: 10, a: 0.4},
    {x: left + 70, y: 23.5, w: 1, h: 10, a: 0.4},
    {x: left + 49.5, y: 24, w: 18, h: 9, a: 1},
    {x: left + 72, y: 26.5, w: 2, h: 4, a: 0.4},
  ]
  const pieces = [
    {source: `color=${COLOUR.bg}:s=${w * k}x${STATUS_BAR * k},format=rgba`, x: 0, y: 0},
    ...rects.map((rect) => ({source: `color=white@${rect.a}:s=${Math.round(rect.w * k)}x${Math.round(rect.h * k)},`
      + 'format=rgba', x: Math.round(rect.x * k), y: Math.round(rect.y * k)})),
    {source: wifiIcon({k}), x: Math.round((left + 25) * k), y: 23 * k},
    {...roundRect({w: 126 * k, h: 37 * k, r: 18.5 * k, colour: 'black'}), x: (w / 2 - 63) * k, y: 11 * k},
    {...roundRect({w: 134 * k, h: 5 * k, r: 2.5 * k, colour: 'white'}), x: (w / 2 - 67) * k, y: (h - 13) * k},
  ]
  const inputs = ['-f', 'lavfi', '-i', `color=black@0:s=${w * k}x${h * k},format=rgba`]
  const steps = []
  let last = '0:v'
  pieces.forEach((piece, i) => {
    inputs.push('-f', 'lavfi', '-i', piece.source)
    steps.push(`[${last}][${i + 1}:v]overlay=${piece.x}:${piece.y}:format=auto[p${i}]`)
    last = `p${i}`
  })
  steps.push(`[${last}]drawtext=fontfile='${STATUS_FONT}':textfile='${time}':fontsize=${17 * k}:fontcolor=white`
    + `:x=${(ear * k) / 2}-text_w/2:y=${20 * k}[status]`)
  ffmpeg([...inputs, '-frames:v', '1', '-filter_complex', steps.join(';'), '-map', '[status]', out])
}

const wifiIcon = ({k}) => {
  const w = 17 * k
  const h = 12 * k
  const d = `hypot(X-${w / 2},${h}-Y)`
  const inBand = (from, to) => `between(${d},${from * k},${to * k})`
  const inWedge = `lt(abs(atan2(X-${w / 2},${h}-Y)),0.79)`
  const lit = `(${inBand(0, 3)}+${inBand(5.2, 7.6)}+${inBand(9.6, 12)})*${inWedge}`
  return `color=white:s=${w}x${h},format=rgba,geq=r=255:g=255:b=255:a='255*gt(${lit},0)'`
}

const shadow = ({w, h, blur, alpha, x, y}) => ({
  source: `color=black:s=${w + 4 * blur}x${h + 4 * blur},format=rgba,`
    + `geq=r=0:g=0:b=0:a='${alpha}*between(X,${2 * blur},${w + 2 * blur})*between(Y,${2 * blur},${h + 2 * blur})',`
    + `boxblur=${blur}:2`,
  x: x - 2 * blur,
  y: y - 2 * blur,
})

const roundRect = ({w, h, r, colour, x = 0, y = 0}) => ({
  source: `color=${colour}:s=${Math.round(w)}x${Math.round(h)},format=rgba,`
    + `geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='${roundAlpha({w: Math.round(w), h: Math.round(h), r})}'`,
  x,
  y,
})

export const roundAlpha = ({w, h, r}) =>
  `255*clip(${r}+0.5-hypot(max(0,max(${r}-X-0.5,X+0.5-${w - r})),max(0,max(${r}-Y-0.5,Y+0.5-${h - r}))),0,1)`

const roundMask = ({w, h, r}) => `geq=lum='${roundAlpha({w, h, r})}'`

const ffmpeg = (list) => execFileSync('ffmpeg', ['-y', '-hide_banner', '-loglevel', 'error', ...list],
  {stdio: ['ignore', 'inherit', 'inherit']})
