import {test} from 'node:test'
import assert from 'node:assert/strict'
import net from 'node:net'
import {openShell} from '../src/telnet.js'

const startBox = async ({password = null, names = ['box']} = {}) => {
  const logins = []
  const sockets = []
  const server = net.createServer((socket) => {
    sockets.push(socket)
    const state = {stage: 'name', bytes: []}
    socket.on('error', () => {})
    socket.write(`${names[Math.min(sockets.length, names.length) - 1]} login: `)
    socket.on('data', (data) => {
      if (state.stage === 'stream') return state.bytes.push(data)
      for (const line of data.toString().split('\r\n').filter(Boolean)) {
        if (state.stage === 'name') {
          state.stage = password ? 'password' : 'shell'
          socket.write(password ? 'Password: ' : '# ')
        } else if (state.stage === 'password') {
          logins.push(line)
          state.stage = 'shell'
          socket.write('# ')
        } else if (line.startsWith('exec ')) {
          state.stage = 'stream'
          socket.write('\r\nREADY 5\r\n')
        } else {
          const marker = /^echo "(__FM_[0-9a-f]+__)/.exec(line)?.[1]
          if (marker) socket.write(`${marker}0${marker}\r\n`)
        }
      }
    })
    socket.state = state
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {port: server.address().port, logins, sockets, close: () => {
    sockets.forEach((socket) => socket.destroy())
    server.close()
  }}
}

test('a stream uses a second login with the password that worked, and carries bytes', async (t) => {
  const box = await startBox({password: 'secret'})
  t.after(box.close)
  const asked = []
  const shell = await openShell({host: '127.0.0.1', port: box.port,
    passwordFor: (prompt) => (asked.push(prompt), 'secret')})
  const stream = await shell.openStream('/tmp/program')
  const said = []
  await new Promise((resolve) => stream.onData((data) => {
    said.push(data.toString())
    if (/READY/.test(said.join(''))) resolve()
  }))
  await stream.write(Buffer.from([1, 2, 200]))
  await new Promise((resolve) => setTimeout(resolve, 50))
  assert.equal(asked.length, 1)
  assert.deepEqual(box.logins, ['secret', 'secret'])
  assert.match(said.join(''), /READY 5/)
  assert.deepEqual([...Buffer.concat(box.sockets[1].state.bytes)], [1, 2, 200])
  shell.close()
})

test('a second login at a box with another name is refused before the password', async (t) => {
  for (const password of ['secret', null]) {
    const box = await startBox({password, names: ['freetvbox-aaaa', 'freetvbox-bbbb', 'M616T']})
    t.after(box.close)
    const shell = await openShell({host: '127.0.0.1', port: box.port, passwordFor: () => 'secret'})
    for (let tries = 0; tries < 2; tries++) {
      await assert.rejects(shell.openStream('/tmp/program'), {code: 'auth', message: /another box/})
    }
    assert.deepEqual(box.logins, password ? ['secret'] : [])
    assert.ok(box.sockets.slice(1).every(({state}) => state.stage === 'name'))
    shell.close()
  }
})

test('a second login at the same box name works', async (t) => {
  const box = await startBox({password: 'secret', names: ['freetvbox-aaaa']})
  t.after(box.close)
  const shell = await openShell({host: '127.0.0.1', port: box.port, password: 'secret'})
  await shell.openStream('/tmp/program')
  assert.deepEqual(box.logins, ['secret', 'secret'])
  shell.close()
})

test('the end of the first connection ends the stream too', async () => {
  for (const end of ['close', 'cut']) {
    const box = await startBox()
    const shell = await openShell({host: '127.0.0.1', port: box.port})
    const stream = await shell.openStream('/tmp/program')
    const closed = new Promise((resolve) => stream.onClose(resolve))
    shell[end]()
    await closed
    await assert.rejects(stream.write(Buffer.from('x')), {code: 'closed'})
    box.close()
  }
})
