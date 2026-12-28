import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const OUT = fileURLToPath(new URL('../../docs/public/diagrams/', import.meta.url))
const ICONS = JSON.parse(readFileSync(new URL('./lucide-icons.json', import.meta.url), 'utf8'))

export const buildDiagrams = (only) => {
  mkdirSync(OUT, { recursive: true })
  Object.entries(diagrams)
    .filter(([name]) => !only || only.includes(name))
    .forEach(([name, draw]) => {
      Object.entries(themes).forEach(([themeName, theme]) => {
        writeFileSync(`${OUT}${name}-${themeName}.svg`, svg({ ...draw(theme), theme }))
      })
    })
}

const themes = {
  light: {
    text: '#0b1117', muted: '#46525e', faint: '#5b6773', line: '#9aa7b3', panel: '#f1f4f7',
    tile: '#e6ebf0', page: '#ffffff',
    tones: {
      amber: '#b45309', sky: '#0369a1', fuchsia: '#a21caf', cyan: '#0e7490', orange: '#c2410c',
      indigo: '#4338ca', violet: '#6d28d9', green: '#15803d', blue: '#1d4ed8', rose: '#be123c',
      neutral: '#46525e'
    }
  },
  dark: {
    text: '#f2f5f7', muted: '#a9b4be', faint: '#8d9aa7', line: '#4a5866', panel: '#141c24',
    tile: '#1c2630', page: '#0b1117',
    tones: {
      amber: '#fbbf24', sky: '#38bdf8', fuchsia: '#e879f9', cyan: '#67e8f9', orange: '#fb923c',
      indigo: '#818cf8', violet: '#a78bfa', green: '#4ade80', blue: '#60a5fa', rose: '#fb7185',
      neutral: '#a9b4be'
    }
  }
}

const endpoint = ({ x, y, icon, tone, title, sub = [] }, t) => [
  `<rect x="${x - 26}" y="${y}" width="52" height="52" rx="12" fill="${t.tile}"/>`,
  iconAt({ name: icon, x: x - 13, y: y + 13, size: 26, colour: t.tones[tone] }),
  text({ x, y: y + 78, text: title, size: 15, weight: 600, fill: t.text }),
  ...sub.map((line, i) => text({ x, y: y + 98 + i * 17, text: line, size: 13, fill: t.muted }))
].join('')

const fact = ({ x, y, icon, title, sub, t }) => [
  iconAt({ name: icon, x, y: y - 14, size: 18, colour: t.muted }),
  text({ x: x + 28, y, text: title, size: 14, weight: 600, fill: t.text, anchor: 'start' }),
  text({ x: x + 28, y: y + 19, text: sub, size: 12.5, fill: t.muted, anchor: 'start' })
].join('')

const link = ({ d, t, dashed = false, arrow = false }) =>
  `<path d="${d}" fill="none" stroke="${t.line}" stroke-width="1.5" stroke-linecap="round"${dashed ? ' stroke-dasharray="4 4"' : ''}${arrow ? ' marker-end="url(#tip)"' : ''}/>`

const note = ({ x, y, text: content, t, anchor = 'middle' }) =>
  text({ x, y, text: content, size: 12.5, fill: t.muted, anchor, halo: t.page })

const iconAt = ({ name, x, y, size, colour }) =>
  `<g transform="translate(${x} ${y}) scale(${size / 24})" fill="none" stroke="${colour}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">${ICONS[name]}</g>`

const text = ({ x, y, text: content, size, weight = 400, fill, anchor = 'middle', halo }) =>
  `<text x="${x}" y="${y}" font-size="${size}" font-weight="${weight}" fill="${fill}" text-anchor="${anchor}"${halo ? ` stroke="${halo}" stroke-width="6" stroke-linejoin="round" paint-order="stroke"` : ''}>${escape(content)}</text>`

const svg = ({ width, height, body, theme }) => [
  `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${width} ${height}" width="${width}" height="${height}" font-family="Inter, -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif">`,
  `<defs><marker id="tip" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M1 1.5 L8 5 L1 8.5" fill="none" stroke="${theme.line}" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/></marker></defs>`,
  ...body,
  '</svg>',
  ''
].join('\n')

const escape = (content) => content.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')


const keyTile = ({ x, y, key, t, size = 64 }) => {
  const half = size / 2
  const iconSize = size * 0.44
  const face = key.icon
    ? iconAt({ name: key.icon, x: x - iconSize / 2, y: y + half - iconSize / 2, size: iconSize, colour: t.text })
    : key.red
      ? `<circle cx="${x}" cy="${y + half}" r="${size * 0.234}" fill="${t.tones.rose}"/>`
      : text({ x, y: y + half + size * 0.16, text: key.name, size: size * 0.406, weight: 600, fill: t.text })
  return [
    `<rect x="${x - half}" y="${y}" width="${size}" height="${size}" rx="14" fill="${t.tile}"/>`,
    face,
    key.icon || key.red ? text({ x, y: y + size + 22, text: key.name, size: 13, fill: t.muted }) : ''
  ].join('')
}

const keys = [
  { name: 'Up', icon: 'arrow-up' },
  { name: 'Down', icon: 'arrow-down' },
  { name: 'Left', icon: 'arrow-left' },
  { name: 'Right', icon: 'arrow-right' },
  { name: '6' },
  { name: '9' },
  { name: '1' },
  { name: '5' },
  { name: 'Red', red: true }
]

const wrapPath = ({ x1, y1, x2, y2, mid, r = 8 }) =>
  `M${x1} ${y1} V${mid - r} Q${x1} ${mid} ${x1 - r} ${mid} H${x2 + r} Q${x2} ${mid} ${x2} ${mid + r} V${y2}`

const detourPanel = ({ x, y, w, h, title, lines, t, size = 13, titleSize = 15 }) => [
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="18" fill="${t.panel}" stroke="${t.line}" stroke-width="1.5" stroke-dasharray="4 4"/>`,
  text({ x: x + 22, y: y + 32, text: title, size: titleSize, weight: 650, fill: t.text, anchor: 'start' }),
  ...lines.map((line, i) => text({ x: x + 22, y: y + 58 + i * 20, text: line, size, fill: t.muted, anchor: 'start' }))
].join('')

const serviceMode = (t) => {
  const top = [160, 280, 400, 520]
  const mid = [160, 280, 400, 520]
  const right = top[3]
  const rowTwo = 248
  const panelY = 372
  const rowFour = 498
  const panelTwoY = 602
  const rowFive = 730
  const row = (xs, y, from) => xs.slice(0, -1).map((x, i) => link({ d: `M${x + 38} ${y + 32} H${xs[i + 1] - 42}`, t, arrow: true }))
  const redX = 250
  const modeX = 430
  return {
    width: 680,
    height: 870,
    body: [
      endpoint({ x: 130, y: 36, icon: 'power', tone: 'green', title: 'Power on', sub: ['plug in and', 'switch on'] }, t),
      endpoint({ x: 340, y: 36, icon: 'tv', tone: 'sky', title: 'Welcome to Fetch', sub: ['wait for', 'this screen'] }, t),
      endpoint({ x: 550, y: 36, icon: 'timer', tone: 'amber', title: '14 seconds', sub: ['to press all', 'nine keys'] }, t),
      link({ d: 'M170 62 H296', t, arrow: true }),
      link({ d: 'M386 62 H502', t, arrow: true }),
      link({ d: 'M340 170 V196', t, arrow: true }),
      text({ x: 340, y: 224, text: 'Press the keys in this order', size: 15, weight: 600, fill: t.text }),
      ...keys.slice(0, 4).map((key, i) => keyTile({ x: top[i], y: rowTwo, key, t })),
      ...row(top, rowTwo),
      link({ d: `M${right} ${rowTwo + 96} V${panelY - 4}`, t, dashed: true, arrow: true }),
      note({ x: right - 12, y: rowTwo + 112, text: 'No 123 button? Go straight to 6', t, anchor: 'end' }),
      detourPanel({
        x: 40, y: panelY, w: 600, h: 100, t,
        title: 'Remote with a 123 button?',
        lines: ['Cup your hand over the top end of the remote, press 123, then lift it off.', 'Number mode lasts about 4 seconds, so press 6, 9, 1, 5 straight away.']
      }),
      link({ d: `M${mid[0]} ${panelY + 100} V${rowFour - 4}`, t, dashed: true, arrow: true }),
      ...keys.slice(4, 8).map((key, i) => keyTile({ x: mid[i], y: rowFour, key, t })),
      ...row(mid, rowFour),
      link({ d: `M${mid[3]} ${rowFour + 96 - 26} V${panelTwoY - 4}`, t, dashed: true, arrow: true }),
      note({ x: mid[3] - 12, y: rowFour + 90, text: 'No 123 button? Go straight to Red', t, anchor: 'end' }),
      detourPanel({
        x: 40, y: panelTwoY, w: 600, h: 92, t,
        title: 'Remote with a 123 button?',
        lines: ['After 5, cup the top end again and press 123 to leave number mode.', 'Then lift your hand off and press Red.']
      }),
      link({ d: `M${redX} ${panelTwoY + 92} V${rowFive - 6}`, t, dashed: true, arrow: true }),
      keyTile({ x: redX, y: rowFive, key: keys[8], t }),
      link({ d: `M${redX + 38} ${rowFive + 32} H${modeX - 44}`, t, arrow: true }),
      endpoint({ x: modeX, y: rowFive + 6, icon: 'refresh-cw', tone: 'violet', title: 'Service Mode', sub: ['the box restarts', 'in a second or two'] }, t)
    ]
  }
}

const serviceModePhone = (t) => {
  const size = 56
  const xs = [54, 138, 222, 306]
  const rowTwo = 262
  const panelY = 384
  const rowFour = 546
  const panelTwoY = 644
  const rowFive = 790
  const row = (list, y) => list.slice(0, -1).map((x, i) => link({ d: `M${x + 32} ${y + 28} H${list[i + 1] - 36}`, t, arrow: true }))
  const redX = 100
  const modeX = 250
  return {
    width: 360,
    height: 930,
    body: [
      `<rect x="20" y="20" width="320" height="176" rx="18" fill="${t.panel}"/>`,
      fact({ x: 44, y: 62, icon: 'power', title: 'Power on', sub: 'plug in and switch on', t }),
      fact({ x: 44, y: 112, icon: 'tv', title: 'Welcome to Fetch', sub: 'wait for this screen', t }),
      fact({ x: 44, y: 162, icon: 'timer', title: '14 seconds', sub: 'to press all nine keys', t }),
      link({ d: 'M180 200 V222', t, arrow: true }),
      text({ x: 180, y: 246, text: 'Press the keys in this order', size: 15, weight: 600, fill: t.text }),
      ...keys.slice(0, 4).map((key, i) => keyTile({ x: xs[i], y: rowTwo, key, t, size })),
      ...row(xs, rowTwo),
      link({ d: `M${xs[3]} ${rowTwo + 88} V${panelY - 4}`, t, dashed: true, arrow: true }),
      note({ x: xs[3] - 12, y: rowTwo + 104, text: 'No 123 button? Go straight to 6', t, anchor: 'end' }),
      detourPanel({
        x: 20, y: panelY, w: 320, h: 132, t, size: 12.5, titleSize: 14,
        title: 'Remote with a 123 button?',
        lines: ['Cup your hand over the top end,', 'press 123, then lift it off. Number', 'mode lasts about 4 seconds, so', 'press 6, 9, 1, 5 straight away.']
      }),
      link({ d: `M${xs[0]} ${panelY + 132} V${rowFour - 4}`, t, dashed: true, arrow: true }),
      ...keys.slice(4, 8).map((key, i) => keyTile({ x: xs[i], y: rowFour, key, t, size })),
      ...row(xs, rowFour),
      link({ d: `M${xs[3]} ${rowFour + 62} V${panelTwoY - 4}`, t, dashed: true, arrow: true }),
      note({ x: xs[3] - 12, y: rowFour + 82, text: 'No 123 button? Go straight to Red', t, anchor: 'end' }),
      detourPanel({
        x: 20, y: panelTwoY, w: 320, h: 110, t, size: 12.5, titleSize: 14,
        title: 'Remote with a 123 button?',
        lines: ['After 5, cup the top end again and', 'press 123 to leave number mode.', 'Then lift your hand off, press Red.']
      }),
      link({ d: `M${redX} ${panelTwoY + 110} V${rowFive - 6}`, t, dashed: true, arrow: true }),
      keyTile({ x: redX, y: rowFive, key: keys[8], t, size }),
      link({ d: `M${redX + 32} ${rowFive + 28} H${modeX - 40}`, t, arrow: true }),
      endpoint({ x: modeX, y: rowFive + 2, icon: 'refresh-cw', tone: 'violet', title: 'Service Mode', sub: ['the box restarts', 'in a second or two'] }, t)
    ]
  }
}

const SCREEN_BOXES = [
  { box: [275, 158, 1110, 70], label: '频道:udp://239.255.0.1:5001' },
  { box: [1405, 163, 330, 69], label: '720P50HZ' },
  { box: [277, 255, 434, 75] },
  { box: [722, 258, 243, 79] },
  { box: [1207, 262, 483, 80], label: 'IP : 10.123.45.67' },
  { box: [280, 400, 377, 66], label: '[1] 扫描串号' },
  { box: [280, 489, 377, 66], label: '[2] 系统信息' },
  { box: [282, 577, 376, 66], label: '[3] Tuner测试' },
  { box: [282, 665, 376, 66], label: '[4] Disk测试' },
  { box: [284, 753, 375, 66], label: '[5] WIFI测试' },
  { box: [284, 840, 375, 66], label: '[6] 检查测试结果' },
  { box: [285, 927, 374, 66], label: '[7] 确认串号' },
  { box: [286, 1014, 373, 66], label: '[8] 启动模式' },
  { box: [287, 1101, 372, 65], label: '[0] 其他测试' },
  { box: [722, 408, 964, 77], label: '串号 : 000000000000000' },
  { box: [722, 518, 963, 76], label: 'MAC : 00:00:00:00:00:00' },
  { box: [724, 735, 436, 75], label: '产品ID:M616T' },
  { box: [1202, 737, 480, 75], label: '主芯片版本:7439B0' },
  { box: [724, 845, 956, 150], label: 'kernel0版本:3.7.12051 root0版本:3.7.12051', second: 'kernel1版本:3.7.12096 root1版本:3.7.12096' },
  { box: [724, 1018, 954, 74], label: '厂测版本:1.0.1832 BOLT版本:1.29.2685' },
  { box: [724, 1102, 476, 64] },
  { box: [1222, 1104, 455, 65], label: '板标 : 000000000' },
  { box: [287, 1188, 870, 76], label: '[左][右] 切换频道 [上][下] 调节音量' },
  { box: [287, 1274, 1085, 76], label: '测试项通过数: 5，剩余数: 19', yellow: true },
  { box: [287, 1372, 1083, 64], label: '老化时间: 0 天 0 小时 0 分钟', yellow: true }
]

const serviceScreen = (t) => {
  const k = 0.405
  const sx = (px) => 56 + (px - 275) * k
  const sy = (py) => 40 + (py - 150) * k
  const screen = SCREEN_BOXES.map(({ box: [x, y, w, h], label, second, yellow }) => {
    const rect = `<rect x="${sx(x).toFixed(1)}" y="${sy(y).toFixed(1)}" width="${(w * k).toFixed(1)}" height="${(h * k).toFixed(1)}" fill="${yellow ? '#f2f21a' : '#1414e6'}"/>`
    const fill = yellow ? '#d81010' : '#ffffff'
    const line = (content, row) => content
      ? `<text x="${(sx(x) + 5).toFixed(1)}" y="${(sy(y) + (h * k) * (second ? 0.38 : 0.7) + row * 26).toFixed(1)}" font-size="${second ? 15 : 17}" fill="${fill}">${escape(content)}</text>`
      : ''
    return rect + line(label, 0) + line(second, 1)
  }).join('')
  const badge = ({ x, y, n, tone, size = 12 }) => [
    `<circle cx="${x}" cy="${y}" r="${size}" fill="${t.tones[tone]}" stroke="${t.page}" stroke-width="2"/>`,
    text({ x, y: y + 5, text: String(n), size: 14, weight: 700, fill: t.page })
  ].join('')
  const ipBox = SCREEN_BOXES[4].box
  const callouts = [
    badge({ x: 648, y: sy(302), n: 1, tone: 'amber', size: 14 }),
    badge({ x: 34, y: sy(530), n: 2, tone: 'rose' }),
    badge({ x: 648, y: sy(600), n: 3, tone: 'indigo' }),
    badge({ x: 34, y: sy(193), n: 4, tone: 'neutral' }),
    badge({ x: 648, y: sy(1226), n: 5, tone: 'sky' }),
    badge({ x: 34, y: sy(1312), n: 6, tone: 'green' })
  ].join('')
  const items = [
    { n: 1, tone: 'amber', title: 'Write this down: the box address', sub: 'The installer connects here. It changes every time.' },
    { n: 2, tone: 'rose', title: 'Factory tests. Do not press the number keys', sub: 'Number keys start tests that can erase data.' },
    { n: 3, tone: 'indigo', title: 'Box details', sub: 'Serial, MAC, model M616T, chip, firmware, board.' },
    { n: 4, tone: 'neutral', title: 'Test stream and video mode', sub: 'Safe to ignore.' },
    { n: 5, tone: 'sky', title: 'Left and Right change channel', sub: 'Up and Down change the volume.' },
    { n: 6, tone: 'green', title: 'Test counters', sub: 'Tests passed, tests left, and burn-in time.' }
  ]
  const top = 630
  const legend = items.map((item, i) => {
    const y = top + i * 50
    return badge({ x: 34, y: y + 4, n: item.n, tone: item.tone }) +
      text({ x: 60, y, text: item.title, size: 14.5, weight: 600, fill: t.text, anchor: 'start' }) +
      text({ x: 60, y: y + 19, text: item.sub, size: 13, fill: t.muted, anchor: 'start' })
  }).join('')
  return {
    width: 680,
    height: top + items.length * 50 + 10,
    body: [
      `<rect x="10" y="14" width="660" height="580" rx="12" fill="#0a0f2c"/>`,
      screen,
      `<rect x="${(sx(ipBox[0]) - 4).toFixed(1)}" y="${(sy(ipBox[1]) - 4).toFixed(1)}" width="${(ipBox[2] * k + 8).toFixed(1)}" height="${(ipBox[3] * k + 8).toFixed(1)}" rx="4" fill="none" stroke="${t.tones.amber === '#b45309' ? '#fbbf24' : t.tones.amber}" stroke-width="3"/>`,
      callouts,
      legend
    ]
  }
}

const diagrams = { 'service-mode': serviceMode, 'service-mode-phone': serviceModePhone, 'service-screen': serviceScreen, 'service-screen-phone': serviceScreen }

if (process.argv[1] === fileURLToPath(import.meta.url)) buildDiagrams(process.argv[2]?.split(','))
