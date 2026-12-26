import {test, before, after} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import {createRequire} from 'node:module'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp, waitForPorts} from './programs.mjs'

const repo = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..')
const SHOTS = process.env.IOS_SHOTS_DIR
const API_DELAY_MS = 400
const SHORT_VIEWPORT_PX = 47
const RECORD_AFTER_TAP_MS = 1500
const SHOT_WAIT_MS = 1500

const PHONES = [
  {name: 'iphone-se', width: 375, height: 667, top: 20, bottom: 0},
  {name: 'iphone-14', width: 390, height: 844, top: 47, bottom: 34},
  {name: 'iphone-15-pro', width: 393, height: 852, top: 59, bottom: 34},
  {name: 'iphone-15-pro-max', width: 430, height: 932, top: 59, bottom: 34},
]

const ROUTES = ['remote', 'on-now', 'live-radio', 'guide', 'radio-guide', 'recordings', 'scheduled',
  'settings', 'settings/system', 'settings/about', 'settings/status', 'settings/parental-controls',
  'settings/network', 'settings/this-device', 'watch', 'games']

const TABS = ['remote', 'on-now', 'guide', 'recordings', 'settings']

const PAGE_LINKS = [
  {from: 'on-now', link: '#view-on-now .segments a[href="#live-radio"]', target: 'view-live-radio'},
  {from: 'guide', link: '#view-guide .segments a[href="#radio-guide"]', target: 'view-guide'},
  {from: 'recordings', link: '#view-recordings .segments a[href="#scheduled"]',
    target: 'view-scheduled'},
  {from: 'settings', link: '#settings-index a[href="#settings/system"]', target: 'view-settings'},
]

const shellOf = (page) => page.evaluate(() => {
  const tabs = document.getElementById('tabs').getBoundingClientRect()
  const overflowOf = (element) => {
    const style = getComputedStyle(element)
    return `${style.overflowX} ${style.overflowY}`
  }
  return {
    tabs: [tabs.top, tabs.bottom, tabs.left, tabs.right].map(Math.round),
    html: overflowOf(document.documentElement),
    body: overflowOf(document.body),
  }
})

const loadPlaywright = () => {
  const places = [process.env.PLAYWRIGHT_DIR, repo].filter(Boolean)
  for (const place of places) {
    try {
      return createRequire(path.join(place, 'package.json'))('playwright')
    } catch {}
  }
  return null
}

const playwright = loadPlaywright()
const skip = !playwright && 'Playwright is not installed (set PLAYWRIGHT_DIR)'
const children = []
let work
let webPort
let token
let browser

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const standaloneCss = ({css, phone, short}) => css
  .replaceAll('(display-mode: standalone)', '(min-width: 0px)')
  .replace(/env\(safe-area-inset-(top|bottom|left|right)(?:,[^)]*)?\)/g,
    (_, edge) => `${phone[edge] ?? 0}px`)
  .replaceAll('100lvh', short ? `${phone.height}px` : '100lvh')

const introAlreadyPlayed = () => {
  const now = new Date()
  const day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, '0'),
    String(now.getDate()).padStart(2, '0')].join('-')
  localStorage.setItem('freetvbox.introPlayedOn', day)
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const recordFrames = () => {
  const rectOf = (element) => {
    if (!element || !element.checkVisibility()) return null
    const {top, bottom, left, right} = element.getBoundingClientRect()
    return {top, bottom, left, right}
  }
  const shownView = () => [...document.querySelectorAll('.view')].find((view) => !view.hidden)
  const pageOf = (view) => (view ? [view.id, view.dataset.page].filter(Boolean).join('/') : null)
  window.__frames = []
  window.__recording = false
  const sample = () => {
    if (window.__recording) {
      const view = shownView()
      window.__frames.push({
        at: performance.now(),
        view: pageOf(view),
        tabs: rectOf(document.getElementById('tabs')),
        heading: rectOf(view?.querySelector('h1')),
        shownParts: view ? [...view.querySelectorAll('*')]
          .filter((element) => element.getClientRects().length > 0).length : 0,
      })
    }
    requestAnimationFrame(sample)
  }
  requestAnimationFrame(sample)
}

const openPhone = async ({phone, short}) => {
  const context = await browser.newContext({
    viewport: {width: phone.width, height: phone.height - (short ? SHORT_VIEWPORT_PX : 0)},
    screen: {width: phone.width, height: phone.height},
    deviceScaleFactor: 3,
    isMobile: true,
    hasTouch: true,
  })
  await context.addCookies([{name: 'ftb_token', value: token, url: `http://127.0.0.1:${webPort}/`}])
  await context.addInitScript(introAlreadyPlayed)
  await context.addInitScript(recordFrames)
  const page = await context.newPage()
  await page.route('**/style.css', async (route) => {
    const response = await route.fetch()
    await route.fulfill({response, body: standaloneCss({css: await response.text(), phone, short})})
  })
  await page.route('**/api/v1/**', async (route) => {
    await sleep(API_DELAY_MS)
    await route.fallback()
  })
  return {context, page}
}

const settle = async (page) => {
  await page.waitForLoadState('networkidle').catch(() => {})
  await page.evaluate(() => new Promise((resolve) =>
    requestAnimationFrame(() => requestAnimationFrame(resolve))))
}

const goTo = async (page, route) => {
  await page.evaluate((hash) => { location.hash = hash }, route)
  await page.evaluate((hash) => new Promise((resolve) => {
    const shown = () => location.hash.startsWith(`#${hash}`)
    const check = () => (shown() ? resolve() : setTimeout(check, 20))
    check()
  }), route)
  await settle(page)
}

const layoutOf = (page) => page.evaluate(() => {
  const rectOf = (element) => {
    const {top, bottom, left, right, width, height} = element.getBoundingClientRect()
    return {top, bottom, left, right, width, height}
  }
  const view = [...document.querySelectorAll('.view')].find((candidate) => !candidate.hidden)
  const tabs = document.getElementById('tabs')
  const shownChildren = [...view.querySelectorAll('h1, .row, .segments, .back-link, p, button')]
    .filter((element) => element.checkVisibility() && element.getBoundingClientRect().height > 0)
  const firstContent = shownChildren.map(rectOf).sort((a, b) => a.top - b.top)[0] ?? null
  const clipped = ['html', 'body', '.app'].map((selector) => {
    const element = document.querySelector(selector)
    const style = getComputedStyle(element)
    return {selector, hidden: style.overflowY === 'hidden',
      overflow: element.scrollHeight - element.clientHeight}
  })
  const tabTargets = [...tabs.querySelectorAll('a')]
    .filter((tab) => tab.checkVisibility())
    .map((tab) => {
      const rect = tab.getBoundingClientRect()
      const hit = document.elementFromPoint(rect.left + rect.width / 2, rect.top + rect.height / 2)
      return {view: tab.dataset.view, hits: Boolean(hit && tab.contains(hit))}
    })
  return {
    view: view.id,
    innerHeight,
    tabs: tabs.checkVisibility() ? rectOf(tabs) : null,
    firstContent,
    clipped,
    tabTargets,
    rootBackground: getComputedStyle(document.documentElement).backgroundColor,
    tabBackground: getComputedStyle(tabs).backgroundColor,
  }
})

const bottomOfContent = (page) => page.evaluate(async () => {
  const app = document.getElementById('app')
  const scrollers = [document.scrollingElement, app]
  const nextFrames = () => new Promise((resolve) =>
    requestAnimationFrame(() => requestAnimationFrame(resolve)))
  const atBottom = (scroller) =>
    scroller.scrollTop + scroller.clientHeight >= scroller.scrollHeight - 1
  for (let attempt = 0; attempt < 10; attempt++) {
    for (const scroller of scrollers) scroller.scrollTo(0, scroller.scrollHeight)
    await nextFrames()
    if (scrollers.every(atBottom)) break
  }
  const view = [...document.querySelectorAll('.view')].find((candidate) => !candidate.hidden)
  const shown = [...view.querySelectorAll('*')]
    .filter((element) => element.children.length === 0 && element.checkVisibility()
      && element.getBoundingClientRect().height > 0)
  const bottomOf = (element) => element.getBoundingClientRect().bottom
  const last = shown.sort((a, b) => bottomOf(b) - bottomOf(a))[0]
  const lastBottom = last ? bottomOf(last) : 0
  const lastName = last ? `${last.tagName.toLowerCase()}.${[...last.classList].join('.')}` : ''
  const tabs = document.getElementById('tabs')
  const tabsTop = tabs.checkVisibility() ? tabs.getBoundingClientRect().top : innerHeight
  for (const scroller of scrollers) scroller.scrollTo(0, 0)
  return {lastBottom, lastName, tabsTop}
})

const tabStaysAfterStrayScroll = (page) => page.evaluate(async () => {
  const tabs = document.getElementById('tabs')
  if (!tabs.checkVisibility()) return true
  const before = tabs.getBoundingClientRect().bottom
  for (const element of [document.documentElement, document.body]) element.scrollTop = 60
  await new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)))
  const afterBottom = tabs.getBoundingClientRect().bottom
  for (const element of [document.documentElement, document.body]) element.scrollTop = 0
  return Math.abs(afterBottom - before) < 1
})

const layoutProblems = ({route, layout, content, phone, short, strayScrollKept}) => {
  const problems = []
  const say = (text) => problems.push(`${route}: ${text}`)
  const {tabs, firstContent} = layout
  if (route !== 'pair' && !tabs) say('tab bar is not shown')
  if (tabs && tabs.top < 0) say(`tab bar top ${tabs.top} is above the screen`)
  if (tabs && tabs.bottom > layout.innerHeight + 0.5) {
    say(`tab bar bottom ${tabs.bottom} is below the visible bottom ${layout.innerHeight}`)
  }
  for (const target of layout.tabTargets) {
    if (!target.hits) say(`tab ${target.view} cannot be tapped`)
  }
  if (firstContent && firstContent.top < phone.top) {
    say(`first content row top ${firstContent.top} is under the status bar (${phone.top})`)
  }
  for (const {selector, hidden, overflow} of layout.clipped) {
    if (hidden && overflow > 1) say(`${selector} hides ${overflow}px behind overflow: hidden`)
  }
  if (content.lastBottom > content.tabsTop + 1) {
    say(`${content.lastName} ends at ${content.lastBottom}, under the tab bar at ${
      content.tabsTop}`)
  }
  if (!strayScrollKept) say('a stray root scroll moves the tab bar')
  if (short && layout.rootBackground !== layout.tabBackground) {
    say(`the strip below a short viewport is ${layout.rootBackground}, not the tab bar colour`)
  }
  return problems
}

const framesOfTap = async (page, tab, selector = `#tabs a[data-view="${tab}"]`) => {
  await page.evaluate(() => {
    window.__frames = []
    window.__recording = true
  })
  await page.tap(selector)
  await page.evaluate((span) => new Promise((resolve) => setTimeout(resolve, span)),
    RECORD_AFTER_TAP_MS)
  await settle(page)
  return page.evaluate(() => {
    window.__recording = false
    return window.__frames
  })
}

const frameProblems = ({tab, frames, target = `view-${tab}`}) => {
  const problems = []
  const say = (text) => problems.push(`tap ${tab}: ${text}`)
  const seen = frames.map((frame) => frame.view === target || frame.view?.startsWith?.(target))
  const firstShown = seen.indexOf(true)
  const hidesAgain = firstShown >= 0 && seen.slice(firstShown).includes(false)
  if (hidesAgain) say('view shows, hides, then shows')
  frames.forEach((frame, index) => {
    if (!frame.view) say(`no view is shown at frame ${index}`)
    else if (frame.shownParts === 0) say(`${frame.view} is blank at frame ${index}`)
    const previous = frames[index - 1]
    if (!previous) return
    if (previous.tabs && frame.tabs && Math.abs(previous.tabs.top - frame.tabs.top) > 1) {
      say(`tab bar moves ${previous.tabs.top} -> ${frame.tabs.top} at frame ${index}`)
    }
    if (previous.tabs && !frame.tabs) say(`tab bar disappears at frame ${index}`)
    const sameView = previous.view === frame.view
    if (sameView && previous.heading && frame.heading
      && Math.abs(previous.heading.top - frame.heading.top) > 1) {
      say(`heading jumps ${previous.heading.top} -> ${frame.heading.top} at frame ${index}`)
    }
    if (sameView && previous.heading && !frame.heading) say(`heading vanishes at frame ${index}`)
  })
  const parts = frames.filter((frame) => frame.view?.startsWith(target))
    .map((frame) => frame.shownParts)
  const emptiedAt = parts.findIndex((count, index) =>
    index > 0 && count < Math.max(...parts.slice(0, index)) / 2)
  const refills = emptiedAt > 0
    && Math.max(...parts.slice(emptiedAt)) >= Math.max(...parts.slice(0, emptiedAt))
  if (refills) {
    say(`content empties at frame ${emptiedAt} and fills again`)
  }
  return [...new Set(problems)]
}

const shoot = async ({page, phone, short, route}) => {
  if (!SHOTS) return
  await page.waitForTimeout(SHOT_WAIT_MS)
  const file = `${phone.name}${short ? '-short' : ''}--${route.replace('/', '-')}.png`
  await page.screenshot({path: path.join(SHOTS, file)})
}

before(async () => {
  if (skip) return
  if (SHOTS) fs.mkdirSync(SHOTS, {recursive: true})
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'ios-standalone-'))
  const mock = await startMock({env: {MOCK_LIBRARY: 'full'}, readyMs: 60000})
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--recordings-root', path.join(work, 'root'), '--lengths-file', path.join(work, 'lengths.txt'),
    '--tvheadend-port', String(tvheadendPort), '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  webPort = web.port
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  if (work) fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

for (const phone of PHONES) {
  for (const short of [false, true]) {
    const label = `${phone.name}${short ? ' with the short iOS viewport' : ''}`

    test(`every view fits inside the safe area and above the tab bar on ${label}`, {skip},
      async () => {
        const {context, page} = await openPhone({phone, short})
        await waitForPorts()
        await page.goto(`http://127.0.0.1:${webPort}/#remote`)
        await settle(page)
        const problems = []
        for (const route of ROUTES) {
          await goTo(page, route)
          const layout = await layoutOf(page)
          await shoot({page, phone, short, route})
          const content = await bottomOfContent(page)
          const strayScrollKept = await tabStaysAfterStrayScroll(page)
          problems.push(...layoutProblems({route, layout, content, phone, short,
            strayScrollKept}))
        }
        await context.close()
        assert.deepEqual(problems, [])
      })

    test(`tab switches keep the tab bar and headings still on ${label}`, {skip}, async () => {
      const {context, page} = await openPhone({phone, short})
      await waitForPorts()
      await page.goto(`http://127.0.0.1:${webPort}/#remote`)
      await settle(page)
      const problems = []
      const order = [...TABS.slice(1), ...TABS, 'recordings', 'remote', 'settings', 'guide']
      for (const tab of order) {
        problems.push(...frameProblems({tab, frames: await framesOfTap(page, tab)}))
      }
      await context.close()
      assert.deepEqual(problems, [])
    })

    test(`page links swap views with no blank frame on ${label}`, {skip}, async () => {
      const {context, page} = await openPhone({phone, short})
      const problems = []
      for (const {from, link, target} of PAGE_LINKS) {
        await waitForPorts()
        await page.goto(`http://127.0.0.1:${webPort}/#${from}`)
        await settle(page)
        const frames = await framesOfTap(page, link, link)
        problems.push(...frameProblems({tab: link, frames, target}))
      }
      await context.close()
      assert.deepEqual(problems, [])
    })

    test(`every view keeps one page with the same tab bar and scroll lock on ${label}`, {skip},
      async () => {
        const {context, page} = await openPhone({phone, short})
        await waitForPorts()
        await page.goto(`http://127.0.0.1:${webPort}/#remote`)
        await settle(page)
        await page.evaluate(() => { window.__samePage = true })
        const shell = {}
        for (const route of [...ROUTES, ...ROUTES.slice().reverse()]) {
          await goTo(page, route)
          shell[route] = await shellOf(page)
        }
        const loads = await page.evaluate(() => ({
          samePage: window.__samePage === true,
          navigations: performance.getEntriesByType('navigation').length,
        }))
        await context.close()
        assert.deepEqual(loads, {samePage: true, navigations: 1})
        const first = shell.remote
        const differing = Object.entries(shell)
          .filter(([, measured]) => JSON.stringify(measured) !== JSON.stringify(first))
          .map(([route, measured]) => ({route, measured, remote: first}))
        assert.deepEqual(differing, [])
      })
  }
}
