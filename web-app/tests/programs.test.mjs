import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import {freePort, startWebApp} from './programs.mjs'

const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-programs-'))
const data = path.join(work, 'data')
const children = []
const holders = []

const takenPort = async () => {
  const port = await freePort()
  const holder = net.createServer()
  holders.push(holder)
  await new Promise((resolve) => holder.listen(port, '0.0.0.0', resolve))
  return port
}

const portsFrom = (...choosers) => {
  const chosen = []
  const nextPort = async () => {
    const port = await choosers[Math.min(chosen.length, choosers.length - 1)]()
    chosen.push(port)
    return port
  }
  return {chosen, nextPort}
}

after(() => {
  for (const child of children) child.kill()
  for (const holder of holders) holder.close()
  fs.rmSync(work, {recursive: true, force: true})
})

test('a program that finds its port taken starts again on a new port', async () => {
  const {chosen, nextPort} = portsFrom(takenPort, freePort)
  const {child, port} = await startWebApp({args: ['--data', data], nextPort})
  children.push(child)
  assert.deepEqual([chosen.length, port], [2, chosen[1]])
})

test('a program that only finds taken ports stops after five attempts', async () => {
  const {chosen, nextPort} = portsFrom(takenPort)
  await assert.rejects(startWebApp({args: ['--data', data], nextPort}), /attempt 5[\s\S]*errno=/)
  assert.equal(chosen.length, 5)
})

test('a program that ends for another reason fails at once', async () => {
  const {chosen, nextPort} = portsFrom(freePort)
  await assert.rejects(startWebApp({args: ['--no-such-flag', 'x'], nextPort}),
    /ended with code 2 .*attempt 1/)
  assert.equal(chosen.length, 1)
})
