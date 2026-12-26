import {execFileSync, spawn} from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const BUILDS = path.join(repo, 'build/web-tests')
const PORT_CLAIMS = path.join(os.tmpdir(), 'freetvbox-test-ports')
const LOWEST_PORT = 20000
const PORT_SPAN = 25000
const START_ATTEMPTS = 5
const READY_MS = 5000
const POLL_MS = 50
const PORTS_WAIT_MS = 40000
const CLOSED_CONNECTIONS_AT_MOST = 7000
const OUTPUT_KEPT = 4000
const PORT_TAKEN = new RegExp(
  `EADDRINUSE|WEB FAILED listen port \\d+ errno=${os.constants.errno.EADDRINUSE}\\b`)

const claimedPorts = []

export const buildWebApp = async () => {
  const folder = path.join(BUILDS, runName())
  const binary = path.join(folder, 'web-app/freetvbox-web-host')
  const lock = path.join(folder, 'lock')
  const failure = path.join(folder, 'failure')
  fs.mkdirSync(folder, {recursive: true})
  while (!fs.existsSync(binary)) {
    if (fs.existsSync(failure)) throw new Error(fs.readFileSync(failure, 'utf8'))
    if (claim(lock)) buildUnderLock({folder, binary, lock, failure})
    else if (holderDied(lock)) fs.rmSync(lock, {force: true})
    else await sleep(POLL_MS)
  }
  return binary
}

export const startWebApp = async ({args, env = {}, readyMs, nextPort}) => {
  const binary = await buildWebApp()
  const {child, ports: [port]} = await startProgram({command: binary, portCount: 1, readyMs,
    nextPort, readyText: 'WEB READY', args: ([chosen]) => ['--port', String(chosen), ...args],
    env: () => env, urls: ([chosen]) => [`http://127.0.0.1:${chosen}/`]})
  return {child, port}
}

export const startMock = async ({env = {}, readyMs} = {}) => {
  const {child, ports: [tvheadendPort, freetvboxdPort]} = await startProgram({command: 'node',
    portCount: 2, readyMs, args: () => [path.join(repo, 'tools/web-app-mock.mjs')],
    env: ([tvheadend, freetvboxd]) => ({...env,
      MOCK_TVHEADEND_PORT: String(tvheadend), MOCK_FREETVBOXD_PORT: String(freetvboxd)}),
    urls: ([tvheadend, freetvboxd]) => [`http://127.0.0.1:${tvheadend}/api/serverinfo`,
      `http://127.0.0.1:${freetvboxd}/mock/control`]})
  return {child, tvheadendPort, freetvboxdPort}
}

export const freePort = async () => {
  fs.mkdirSync(PORT_CLAIMS, {recursive: true})
  while (true) {
    const port = LOWEST_PORT + Math.floor(Math.random() * PORT_SPAN)
    const claimPath = path.join(PORT_CLAIMS, String(port))
    if (!claim(claimPath)) continue
    claimedPorts.push(claimPath)
    if (await canListen(port, '0.0.0.0') && await canListen(port, '127.0.0.1')) return port
  }
}

export const waitForPorts = async () => {
  const deadline = Date.now() + PORTS_WAIT_MS
  while (closedConnections() > CLOSED_CONNECTIONS_AT_MOST && Date.now() < deadline) await sleep(500)
}

export const waitFor = async (url, readyMs = READY_MS) => {
  const deadline = Date.now() + readyMs
  while (Date.now() < deadline) {
    try {
      return await fetch(url)
    } catch {
      await sleep(POLL_MS)
    }
  }
  throw new Error(`No answer from ${url}`)
}

const startProgram = async ({command, portCount, args, env, urls, readyText = '',
  readyMs = READY_MS, nextPort = freePort}) => {
  for (let attempt = 1; ; attempt++) {
    const ports = []
    while (ports.length < portCount) ports.push(await nextPort())
    const program = launch({command, args: args(ports), env: env(ports)})
    const failure = await failureToStart({program, urls: urls(ports), readyText, readyMs})
    if (!failure) return {child: program.child, ports}
    program.child.kill()
    if (PORT_TAKEN.test(program.output) && attempt < START_ATTEMPTS) continue
    throw new Error(`${path.basename(command)} ${failure} on port ${ports.join(' and ')}`
      + ` (attempt ${attempt})\n${program.output}`)
  }
}

const launch = ({command, args, env}) => {
  const child = spawn(command, args,
    {env: {...process.env, ...env}, stdio: ['ignore', 'pipe', 'pipe']})
  const program = {child, output: '', ended: ''}
  for (const stream of [child.stdout, child.stderr]) {
    stream.on('data', (chunk) => {
      program.output = `${program.output}${chunk}`.slice(-OUTPUT_KEPT)
    })
  }
  child.on('error', (error) => { program.ended = `did not run: ${error.message}` })
  child.on('close', (code, signal) => {
    program.ended ||= `ended with ${signal ?? `code ${code}`}`
  })
  return program
}

const closedConnections = () => execFileSync('netstat', ['-an'], {maxBuffer: 64 * 1024 * 1024})
  .toString().split('TIME_WAIT').length - 1

const failureToStart = async ({program, urls, readyText, readyMs}) => {
  const deadline = Date.now() + readyMs
  while (Date.now() < deadline) {
    if (program.ended) return program.ended
    if (program.output.includes(readyText) && await allAnswer(urls)) return program.ended
    await sleep(POLL_MS)
  }
  return `gave no answer in ${readyMs} ms`
}

const allAnswer = async (urls) => {
  try {
    await Promise.all(urls.map((url) => fetch(url)))
    return true
  } catch {
    return false
  }
}

const canListen = (port, host) => new Promise((resolve) => {
  const server = net.createServer()
  server.once('error', () => resolve(false))
  server.listen(port, host, () => server.close(() => resolve(true)))
})

const buildUnderLock = ({folder, binary, lock, failure}) => {
  try {
    if (fs.existsSync(binary)) return
    removeFinishedBuilds()
    execFileSync('sh', [path.join(repo, 'web-app/build-host.sh')],
      {stdio: 'pipe', env: {...process.env, WEB_APP_OUT: folder}})
  } catch (error) {
    fs.writeFileSync(failure, `web-app/build-host.sh failed\n${error.stderr ?? error.message}`)
  } finally {
    fs.rmSync(lock, {force: true})
  }
}

const runName = () => {
  const runner = process.env.NODE_TEST_CONTEXT ? process.ppid : process.pid
  const started = execFileSync('ps', ['-o', 'lstart=', '-p', String(runner)]).toString()
  return `${runner}-${started.replace(/\W+/g, '')}`
}

const removeFinishedBuilds = () => {
  for (const name of fs.readdirSync(BUILDS)) {
    if (!isAlive(parseInt(name, 10))) {
      fs.rmSync(path.join(BUILDS, name), {recursive: true, force: true})
    }
  }
}

const claim = (claimPath) => {
  try {
    fs.symlinkSync(String(process.pid), claimPath)
    return true
  } catch (error) {
    if (error.code === 'EEXIST') return false
    throw error
  }
}

const holderDied = (lock) => {
  try {
    return !isAlive(Number(fs.readlinkSync(lock)))
  } catch {
    return false
  }
}

const isAlive = (pid) => {
  try {
    process.kill(pid, 0)
    return true
  } catch (error) {
    return error.code === 'EPERM'
  }
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

process.on('exit', () => {
  for (const claimPath of claimedPorts) fs.rmSync(claimPath, {force: true})
})
