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
const PHONE = {width: 390, height: 844}
const PIN = '4821'

const loadPlaywright = () => {
  for (const place of [process.env.PLAYWRIGHT_DIR, repo].filter(Boolean)) {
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

const introAlreadyPlayed = () => {
  const now = new Date()
  const day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, '0'),
    String(now.getDate()).padStart(2, '0')].join('-')
  localStorage.setItem('freetvbox.introPlayedOn', day)
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const openPage = async (route) => {
  const context = await browser.newContext({viewport: PHONE, deviceScaleFactor: 2, isMobile: true,
    hasTouch: true})
  await context.addCookies([{name: 'ftb_token', value: token, url: `http://127.0.0.1:${webPort}/`}])
  await context.addInitScript(introAlreadyPlayed)
  const page = await context.newPage()
  await waitForPorts()
  await fetch(`http://127.0.0.1:${webPort}/api/v1/settings-lock/relock`,
    {method: 'POST', headers: {'Authorization': `Bearer ${token}`}})
  await page.goto(`http://127.0.0.1:${webPort}/#${route}`)
  return {context, page}
}

const keepPicture = async (page, name) => {
  const folder = process.env.KIDS_CAPTURES
  if (folder) await page.screenshot({path: path.join(folder, `${name}.png`), fullPage: true})
}

const waitUntil = async (page, check) => {
  for (let attempt = 0; attempt < 100; attempt++) {
    if (await page.evaluate(check)) return
    await new Promise((resolve) => setTimeout(resolve, 50))
  }
  throw new Error('waited too long')
}

const askForPin = async (page) => {
  await page.waitForSelector('#pin-ask[open]')
  return page.evaluate(() => ({title: document.querySelector('#pin-ask-title').textContent,
    body: document.querySelector('#pin-ask-body').textContent,
    twice: !document.querySelector('#pin-ask-again-field').hidden}))
}

before(async () => {
  if (skip) return
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'kids-page-'))
  const mock = await startMock({readyMs: 60000, env: {}})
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

const switchNamed = (page, label) =>
  page.locator('#kids label', {hasText: label}).locator('input[role="switch"]')

const typePin = async (page) => {
  assert.equal((await askForPin(page)).title, 'Type the Settings PIN')
  await page.fill('#pin-ask-pin', PIN)
  await page.waitForSelector('#pin-ask', {state: 'hidden'})
}

test('a lock right after the start of the box is refused, and the switch stays off', {skip}, async () => {
  const {context, page} = await openPage('settings/kids-menu')
  const words = 'The channels are still loading. Try again in 1 minute'
  await page.route('**/api/v1/kids-menu', (route) => route.request().method() === 'PATCH'
    ? route.fulfill({status: 409, json: {error: words}})
    : route.continue())
  await switchNamed(page, 'Lock the kids menu').click()
  await page.getByText(words).waitFor()
  assert.equal(await switchNamed(page, 'Lock the kids menu').isChecked(), false)
  await context.close()
})

test('Kids is in the menu from the start, and the lock asks for a first PIN', {skip}, async () => {
  const {context, page} = await openPage('settings')
  await page.locator('.index-row[data-page="kids-menu"] .index-row-value', {hasText: 'On'}).waitFor()
  await keepPicture(page, 'web-0-first-list')
  await page.click('.index-row[data-page="kids-menu"]')
  await page.waitForSelector('#kids .setting-row')
  assert.equal(await page.textContent('#settings-title'), 'Kids')
  assert.equal((await page.textContent('#settings-back-label')).trim(), 'Settings')
  assert.equal(await switchNamed(page, 'Show Kids in the menu').isChecked(), true)
  assert.equal(await switchNamed(page, 'Lock the kids menu').isChecked(), false)
  assert.equal(await switchNamed(page, 'Stop the kids menu at bedtime').count(), 0)
  await keepPicture(page, 'web-1-open')
  await switchNamed(page, 'Lock the kids menu').click()
  const question = await askForPin(page)
  assert.deepEqual([question.title, question.twice], ['Choose a Settings PIN', true])
  await page.fill('#pin-ask-pin', PIN)
  await page.fill('#pin-ask-again', PIN)
  await page.click('#pin-ask-form button[value="ok"]')
  await switchNamed(page, 'Stop the kids menu at bedtime').waitFor()
  assert.equal(await switchNamed(page, 'Lock the kids menu').isChecked(), true)
  await keepPicture(page, 'web-2-locked')
  await context.close()
})

test('the PIN for Settings is enough for a change, and bedtime times show only with bedtime on', {skip},
  async () => {
  const {context, page} = await openPage('settings/kids-menu')
  await typePin(page)
  const bedtime = switchNamed(page, 'Stop the kids menu at bedtime')
  await bedtime.waitFor()
  assert.equal(await page.locator('#kids .time-fields').count(), 0)
  await bedtime.click()
  await page.waitForSelector('#kids .time-fields')
  assert.equal(await page.locator('#pin-ask[open]').count(), 0)
  await keepPicture(page, 'web-3-bedtime')
  await context.close()
})

test('Watch on TV asks for the PIN while the kids menu is locked and open', {skip}, async () => {
  const {context, page} = await openPage('on-now')
  const answer = await page.evaluate(async () => {
    const {api} = await import('/dom.js')
    await api('POST', 'kids-menu/open')
    const {playOnTv} = await import('/on-tv.js')
    window.__played = playOnTv({channel: 'not-chosen', name: 'ABC NEWS'})
    return true
  })
  assert.equal(answer, true)
  const question = await askForPin(page)
  assert.deepEqual(question, {title: 'Type the Settings PIN', twice: false,
    body: 'The kids menu is open on the TV. The PIN opens the full menu, then plays ABC NEWS.'})
  await keepPicture(page, 'web-4-pin')
  await page.click('#pin-ask-cancel')
  assert.equal(await page.evaluate(() => window.__played), false)
  await page.evaluate(async () => {
    const {playOnTv} = await import('/on-tv.js')
    window.__played = playOnTv({channel: 'not-chosen', name: 'ABC NEWS'})
  })
  await askForPin(page)
  await page.fill('#pin-ask-pin', PIN)
  await page.waitForSelector('#pin-ask', {state: 'hidden'})
  assert.equal(await page.evaluate(() => window.__played), true)
  await context.close()
})

test('Open the full menu uses the PIN for Settings and leaves the kids menu', {skip}, async () => {
  const {context, page} = await openPage('settings/kids-menu')
  await typePin(page)
  await page.evaluate(async () => (await import('/dom.js')).api('POST', 'kids-menu/open'))
  await page.locator('#kids button', {hasText: 'Open the full menu'}).click()
  await waitUntil(page, () => !document.querySelector('#pin-ask[open]'))
  await waitUntil(page, () => document.body.textContent.includes('The full menu is open on the TV'))
  const state = await page.evaluate(async () => (await import('/dom.js')).api('GET', 'kids-menu'))
  assert.equal(state.now.phase, 'full_menu')
  await context.close()
})

test('with no lock, Watch on TV closes the kids menu and asks nothing', {skip}, async () => {
  const {context, page} = await openPage('settings/kids-menu')
  await typePin(page)
  await switchNamed(page, 'Lock the kids menu').waitFor()
  await switchNamed(page, 'Lock the kids menu').click()
  await waitUntil(page, () => !document.querySelector('#kids .time-fields'))
  const answer = await page.evaluate(async () => {
    const {api} = await import('/dom.js')
    await api('POST', 'kids-menu/open')
    const {playOnTv} = await import('/on-tv.js')
    const played = await playOnTv({channel: 'not-chosen', name: 'ABC NEWS'})
    return {played, phase: (await api('GET', 'kids-menu')).now.phase}
  })
  assert.deepEqual(answer, {played: true, phase: 'full_menu'})
  assert.equal(await page.locator('#pin-ask[open]').count(), 0)
  await context.close()
})

test('the intro has its own card, and music shows only while the intro is on', {skip}, async () => {
  const {context, page} = await openPage('settings/kids-menu')
  await typePin(page)
  const intro = switchNamed(page, 'Play the intro')
  const music = switchNamed(page, 'Play music')
  await intro.waitFor()
  const saved = () => page.evaluate(async () => {
    const {kids_intro: plays, kids_intro_music: withMusic} =
      await (await import('/dom.js')).api('GET', 'settings')
    return [plays, withMusic]
  })
  const musicShows = async (on) => {
    for (let attempt = 0; attempt < 100; attempt++) {
      if (await music.count() && await music.isChecked() === on) return
      await new Promise((resolve) => setTimeout(resolve, 50))
    }
    throw new Error('waited too long')
  }
  assert.deepEqual([await intro.isChecked(), await music.isChecked()], [true, true])
  await keepPicture(page, 'web-5-intro-on')
  for (let again = 0; again < 2; again++) {
    await music.click()
    await musicShows(false)
    assert.deepEqual(await saved(), [true, false])
    await intro.click()
    await music.waitFor({state: 'detached'})
    assert.deepEqual(await saved(), [false, false])
    if (!again) await keepPicture(page, 'web-6-intro-off')
    await intro.click()
    await musicShows(false)
    await music.click()
    await musicShows(true)
    assert.deepEqual(await saved(), [true, true])
  }
  await context.close()
})
