import { spawn } from 'node:child_process'
import { mkdtempSync, mkdirSync, rmSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'

const CHROME = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
const baseUrl = process.argv[2] ?? 'http://localhost:4173/freetvbox/'
const shotDir = process.env.SHOT_DIR
const widths = (process.env.WIDTHS ?? '390,768,1280').split(',').map(Number)
const shotWidths = { 1280: 'desktop', 390: 'phone' }
const debugPort = 9333 + Math.floor(Math.random() * 500)
const settleMs = 900
const selector = 'p, li, td, th, h1, h2, h3, h4, h5, h6, .VPFeature .details, .VPHero .tagline'

const main = async () => {
  const profile = mkdtempSync(join(tmpdir(), 'freetvbox-docs-chrome-'))
  const chrome = launchChrome(profile)
  try {
    const page = await openPage()
    const paths = await listPagePaths()
    const failures = []
    for (const width of widths) {
      for (const path of paths) failures.push(...await checkPage({ page, path, width }))
    }
    report(failures)
    process.exitCode = failures.length ? 1 : 0
  } finally {
    const exited = new Promise((resolve) => chrome.once('exit', resolve))
    chrome.kill()
    await exited
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 })
  }
}

const launchChrome = (profile) => spawn(CHROME, [
  '--headless=new', '--use-mock-keychain', '--password-store=basic', '--no-first-run',
  '--hide-scrollbars', '--mute-audio', `--user-data-dir=${profile}`,
  `--remote-debugging-port=${debugPort}`, 'about:blank'
], { stdio: 'ignore' })

const openPage = async () => {
  const target = await waitForTarget()
  const socket = new WebSocket(target.webSocketDebuggerUrl)
  await new Promise((resolve) => socket.addEventListener('open', resolve, { once: true }))
  return cdpClient(socket)
}

const waitForTarget = async () => {
  for (let attempt = 0; attempt < 50; attempt++) {
    const targets = await fetch(`http://127.0.0.1:${debugPort}/json`).then((r) => r.json()).catch(() => [])
    const page = targets.find((target) => target.type === 'page')
    if (page) return page
    await delay(200)
  }
  throw new Error('Chrome did not start')
}

const cdpClient = (socket) => {
  let nextId = 1
  const pending = new Map()
  socket.addEventListener('message', ({ data }) => {
    const message = JSON.parse(data)
    if (!pending.has(message.id)) return
    pending.get(message.id)(message)
    pending.delete(message.id)
  })
  const send = (method, params = {}) => new Promise((resolve, reject) => {
    const id = nextId++
    pending.set(id, (message) => message.error ? reject(new Error(message.error.message)) : resolve(message.result))
    socket.send(JSON.stringify({ id, method, params }))
  })
  const evaluate = async (expression) => {
    const { result } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true })
    return result.value
  }
  return { send, evaluate }
}

const listPagePaths = async () => {
  const xml = await (await fetch(new URL('sitemap.xml', baseUrl))).text()
  const basePath = new URL(baseUrl).pathname
  return [...xml.matchAll(/<loc>([^<]+)<\/loc>/g)].map(([, loc]) => new URL(loc).pathname.slice(basePath.length))
}

const checkPage = async ({ page, path, width }) => {
  await page.send('Emulation.setDeviceMetricsOverride', { width, height: 900, deviceScaleFactor: 1, mobile: false })
  await page.send('Page.navigate', { url: new URL(path, baseUrl).href })
  await delay(settleMs)
  await page.evaluate(`new Promise((resolve) => document.readyState === 'complete'
    ? resolve(true)
    : addEventListener('load', () => resolve(true)))`)
  await page.evaluate('document.fonts.ready.then(() => true)')
  await delay(300)
  const found = await page.evaluate(`(${findRunts})(${JSON.stringify(selector)})`)
  const overflow = await page.evaluate('document.documentElement.scrollWidth - innerWidth')
  if (shotDir && shotWidths[width]) await saveShot({ page, path, width })
  const runts = found.map((runt) => ({ ...runt, path, width }))
  return overflow > 0 ? [...runts, { tag: 'page', word: '(horizontal overflow)', text: `${overflow}px`, path, width }] : runts
}

const saveShot = async ({ page, path, width }) => {
  mkdirSync(shotDir, { recursive: true })
  const name = `${path.replace(/\//g, '-') || 'home'}-${shotWidths[width]}.png`
  const { data } = await page.send('Page.captureScreenshot', { format: 'png' })
  writeFileSync(join(shotDir, name), Buffer.from(data, 'base64'))
}

const findRunts = (selector) => {
  const nestedBlocks = 'pre, ul, ol, p, table, div, svg, script, style, blockquote'
  const isOwnText = (element, node) => {
    const block = node.parentElement.closest(nestedBlocks)
    return !block || !element.contains(block) || block === element
  }
  const isFlowText = (element, node) => {
    const parent = node.parentElement
    return parent === element || getComputedStyle(parent).display === 'inline'
  }
  const lastLineWords = (element) => {
    const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT)
    const words = []
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      if (!isOwnText(element, node) || !isFlowText(element, node)) continue
      let previousEnd = -1
      for (const match of node.data.matchAll(/\S+/g)) {
        const range = document.createRange()
        range.setStart(node, match.index)
        range.setEnd(node, match.index + match[0].length)
        const rects = range.getClientRects()
        const rect = rects[rects.length - 1]
        if (!rect || !rect.width) continue
        const continuesPrevious = match.index === 0 && words.length && words.at(-1).open
          && Math.abs(rect.left - words.at(-1).right) < 1.5
        const word = { word: match[0], top: rect.top, bottom: rect.bottom, right: rect.right, open: false }
        if (continuesPrevious) words[words.length - 1] = { ...word, word: words.at(-1).word + match[0] }
        else words.push(word)
        previousEnd = match.index + match[0].length
      }
      if (words.length) words.at(-1).open = previousEnd === node.data.length
    }
    return words
  }
  return [...document.querySelectorAll(selector)]
    .filter((element) => element.offsetParent && !element.closest('.VPNav, .VPSidebar, .VPDocAside, .VPLocalNav'))
    .flatMap((element) => {
      const words = lastLineWords(element)
      if (words.length < 2) return []
      const last = words.at(-1)
      const sameLine = words.filter((w) => Math.abs(w.top - last.top) < last.bottom - last.top - 2)
      const hasEarlierLine = words.some((w) => w.bottom <= last.top + 2)
      return sameLine.length === 1 && hasEarlierLine
        ? [{ tag: element.tagName.toLowerCase(), word: last.word, text: element.textContent.trim().slice(0, 60) }]
        : []
    })
}

const report = (failures) => {
  if (!failures.length) return console.log('No runts or overflow.')
  const groups = Map.groupBy(failures, ({ path, width }) => `${width}px ${path || '(home)'}`)
  for (const [key, items] of groups) {
    console.log(`${key}: ${items.length}`)
    for (const { tag, word, text } of items) console.log(`  <${tag}> "${word}" in "${text}"`)
  }
  console.log(`\n${failures.length} problems on ${groups.size} page widths`)
}

const delay = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

await main()
