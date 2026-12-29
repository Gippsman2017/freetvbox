import { spawn } from 'node:child_process'
import { mkdtempSync, rmSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'

const CHROME = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
const debugPort = 9333 + Math.floor(Math.random() * 500)

export const withChromePage = async (work) => {
  const profile = mkdtempSync(join(tmpdir(), 'freetvbox-docs-chrome-'))
  const chrome = launchChrome(profile)
  try {
    await work(await openPage())
  } finally {
    const exited = new Promise((resolve) => chrome.once('exit', resolve))
    chrome.kill()
    await exited
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 })
  }
}

export const delay = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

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
