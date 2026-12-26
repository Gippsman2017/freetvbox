import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import {createRequire} from 'node:module'
import os from 'node:os'
import path from 'node:path'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const loadPlaywright = () => {
  try {
    return createRequire(path.join(process.env.PLAYWRIGHT_DIR ?? '', 'package.json'))('playwright')
  } catch {
    return null
  }
}

const playwright = loadPlaywright()
const skip = !playwright && 'Playwright is not installed (set PLAYWRIGHT_DIR)'
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-wake-'))
const children = []
let browser
let base
let recorder
let box
let token

const introAlreadyPlayed = () => {
  localStorage.setItem('freetvbox.introPlayedOn', new Date().toLocaleDateString('en-CA'))
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const openPage = async (route) => {
  const context = await browser.newContext({viewport: {width: 390, height: 844}, isMobile: true,
    hasTouch: true})
  await context.addCookies([{name: 'ftb_token', value: token, url: `${base}/`}])
  await context.addInitScript(introAlreadyPlayed)
  const page = await context.newPage()
  await page.goto(`${base}/#${route}`)
  return page
}

const wakePhone = (page) =>
  page.evaluate(() => { document.dispatchEvent(new Event('visibilitychange')) })

const waitUntil = async (page, check, arg) => {
  for (let attempt = 0; attempt < 100; attempt++) {
    if (await page.evaluate(check, arg)) return
    await page.waitForTimeout(50)
  }
  throw new Error('waited too long')
}

const recorderGet = async (route) => (await fetch(`${recorder}${route}`)).json()

const setEvent = (id, changes) =>
  recorderGet(`/mock/event?id=${id}&set=${encodeURIComponent(JSON.stringify(changes))}`)

const eventsOnNow = async () => {
  const moment = Date.now() / 1000
  return (await recorderGet('/api/epg/events/grid?limit=5000')).entries
    .filter(({start, stop}) => start <= moment && stop > moment)
}

const seen = (page, selector, text) =>
  page.locator(selector, {hasText: text}).first().waitFor({timeout: 5000})

before(async () => {
  if (skip) return
  const mock = await startMock({readyMs: 60000, env: {MOCK_AGENTS: 'on'}})
  children.push(mock.child)
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(mock.tvheadendPort),
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
  recorder = `http://127.0.0.1:${mock.tvheadendPort}`
  box = `http://127.0.0.1:${mock.freetvboxdPort}`
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

test('On now and the Guide show the programme of this moment when the phone wakes', {skip},
  async () => {
    for (const [route, row, title] of [['on-now', '.on-now-title', 'Wake Up News'],
      ['guide', '.programme-title', 'Wake Up Film']]) {
      const page = await openPage(route)
      await page.waitForSelector(row)
      const events = await eventsOnNow()
      for (const {eventId} of events) await setEvent(eventId, {title})
      await wakePhone(page)
      await seen(page, row, title)
      await page.context().close()
    }
  })

test('Scheduled drops a recording that the TV cancelled while the phone slept', {skip}, async () => {
  const page = await openPage('scheduled')
  const name = page.locator('.scheduled-row:not(:has(.rec-badge)) .episode-name')
  await name.first().waitFor()
  const before = await name.count()
  const waiting = (await recorderGet('/mock/upcoming')).entries
    .find(({autorec, enabled, sched_status: status}) => !autorec && enabled !== false &&
      status !== 'recording')
  await fetch(`${recorder}/api/idnode/delete`, {method: 'POST',
    headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: `uuid=${waiting.uuid}`})
  await wakePhone(page)
  await waitUntil(page, (count) => document.querySelectorAll(
    '.scheduled-row:not(:has(.rec-badge)) .episode-name').length < count, before)
  await page.context().close()
})

const onRecorder = (route, form) => fetch(`${recorder}${route}`, {method: 'POST',
  headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: form})

const recordingsAhead = async () => (await recorderGet('/mock/upcoming')).entries
  .filter(({enabled, sched_status: status}) => enabled !== false && status !== 'recording')

const confirmed = async (page) => {
  await page.locator('#confirm-action').click()
}

test('Scheduled shows Cancel no longer after the recording has started', {skip}, async () => {
  const page = await openPage('scheduled')
  await page.waitForSelector('.scheduled-row')
  const entry = (await recordingsAhead()).find(({autorec}) => !autorec)
  const row = page.locator('.scheduled-row', {hasText: entry.disp_title})
    .filter({has: page.locator('button', {hasText: 'Cancel'})}).first()
  await row.waitFor()
  const cancels = page.locator('.scheduled-row button', {hasText: 'Cancel'})
  const before = await cancels.count()
  await onRecorder('/api/idnode/save', `node=${encodeURIComponent(JSON.stringify(
    {uuid: entry.uuid, sched_status: 'recording'}))}`)
  await row.locator('button', {hasText: 'Cancel'}).click()
  await confirmed(page)
  await seen(page, '#toast', 'That recording has already started.')
  await waitUntil(page, (count) => [...document.querySelectorAll('.scheduled-row button')]
    .filter((button) => button.textContent === 'Cancel').length < count, before)
  await page.context().close()
})

test('a series that the TV cancelled goes from the page at the next tap', {skip}, async () => {
  for (const label of ['Pause', 'Cancel series']) {
    const page = await openPage('scheduled')
    await page.waitForSelector('.series-row')
    const [rule] = (await recorderGet('/api/dvr/autorec/grid')).entries
    const row = page.locator('.series-row', {hasText: rule.name}).first()
    await onRecorder('/api/idnode/delete', `uuid=${rule.uuid}`)
    await row.locator('button', {hasText: label}).click()
    if (label !== 'Pause') await confirmed(page)
    await seen(page, '#toast', 'That series is no longer scheduled.')
    await row.waitFor({state: 'detached', timeout: 5000})
    await page.context().close()
  }
})

test('Settings show a value that the TV changed while the phone slept', {skip}, async () => {
  const page = await openPage('settings/system')
  const clock = page.locator('.setting-row', {hasText: 'Clock'}).locator('select')
  await clock.waitFor()
  const shown = await clock.inputValue()
  const {clock: now} = await (await fetch(`${box}/settings`)).json()
  await fetch(`${box}/settings`, {method: 'PATCH', body: JSON.stringify({clock: now === 12 ? 24 : 12}),
    headers: {'Content-Type': 'application/json'}})
  await wakePhone(page)
  await waitUntil(page, (value) => [...document.querySelectorAll('.setting-row')]
    .find((row) => row.textContent.includes('Clock')).querySelector('select').value !== value, shown)
  await page.context().close()
})

test('a new key and a half-typed stream stay when the person comes back to the page', {skip},
  async () => {
    const page = await openPage('settings/mcp-server')
    await page.fill('#agent-name', 'My laptop')
    await page.click('.key-form button')
    await page.waitForSelector('.key-warning')
    const code = () => page.locator('.setup-blocks').innerText()
    const shown = await code()
    await wakePhone(page)
    await page.waitForTimeout(1000)
    assert.equal(await code(), shown)
    await page.evaluate(() => { location.hash = '#settings/streams/add' })
    await page.fill('#stream-address', 'https://example.com/li')
    await wakePhone(page)
    await page.waitForTimeout(1000)
    assert.equal(await page.inputValue('#stream-address'), 'https://example.com/li')
    await page.context().close()
  })

test('a phone that lost its pairing while it slept shows the pairing page', {skip}, async () => {
  const page = await openPage('on-now')
  await page.waitForSelector('.on-now-row')
  await page.context().clearCookies()
  await wakePhone(page)
  await page.waitForSelector('#pair-show', {state: 'visible', timeout: 5000})
  await wakePhone(page)
  assert.equal(await page.evaluate(() => document.body.dataset.view), 'pair')
  await page.context().close()
})
