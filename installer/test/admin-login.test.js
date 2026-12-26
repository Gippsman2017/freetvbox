import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-admin-login-'))
const {ADMIN_PASSWORD_FILE, boxAdminPassword, passwordIn, readAdminPassword} =
  await import('../src/admin-login.js')
const {loadBoxState, saveBoxState} = await import('../src/state.js')

const boxWith = (contents) => {
  const reads = []
  return {reads, run: async (command) => {
    reads.push(command)
    const output = typeof contents === 'function' ? contents(reads.length) : contents
    return {code: 0, output}
  }}
}

let macs = 0
const newMac = () => `00:11:22:33:44:${String(++macs).padStart(2, '0')}`

test('the password is read from the root-only file in the data folder', async () => {
  const shell = boxWith('k7m2pq9xvz4hc8tak7m2pq9x\n')
  assert.equal(await readAdminPassword({shell}), 'k7m2pq9xvz4hc8tak7m2pq9x')
  assert.match(shell.reads[0], new RegExp(`cat ${ADMIN_PASSWORD_FILE}`))
})

test('a fresh install waits until the box has made the password', async () => {
  const shell = boxWith((read) => (read < 3 ? '' : 'made-by-the-box-123\n'))
  assert.equal(await readAdminPassword({shell, seconds: 5, pauseMs: 1}), 'made-by-the-box-123')
  assert.equal(shell.reads.length, 3)
})

test('an install from a second computer with no box.json reads and caches the box password',
  async () => {
    const mac = newMac()
    assert.equal(await loadBoxState(mac), null)
    const password = await boxAdminPassword({shell: boxWith('from-the-box-1234\n'), mac})
    assert.equal(password, 'from-the-box-1234')
    assert.equal((await loadBoxState(mac)).tvheadendPassword, 'from-the-box-1234')
  })

test('a reinstall uses the box password over an old cached one', async () => {
  const mac = newMac()
  await saveBoxState({mac, state: {mac, rootPassword: 'root', tvheadendPassword: 'old-cache-1'}})
  const password = await boxAdminPassword({shell: boxWith('box-wins-12345\n'), mac})
  assert.equal(password, 'box-wins-12345')
  const saved = await loadBoxState(mac)
  assert.equal(saved.tvheadendPassword, 'box-wins-12345')
  assert.equal(saved.rootPassword, 'root')
})

test('the import after a reinstall uses the password the box holds now', async () => {
  const mac = newMac()
  await saveBoxState({mac, state: {mac, tvheadendPassword: 'before-reinstall-1'}})
  const shell = boxWith('after-reinstall-2\n')
  assert.equal(await boxAdminPassword({shell, mac}), 'after-reinstall-2')
  assert.equal(shell.reads.length, 1)
})

test('an import from a box still on 0.63 uses the password cached on this computer', async () => {
  const mac = newMac()
  await saveBoxState({mac, state: {mac, tvheadendPassword: 'computer-side-1'}})
  assert.equal(await boxAdminPassword({shell: boxWith(''), mac}), 'computer-side-1')
})

test('a box with no password and no cache asks for an install first', async () => {
  await assert.rejects(boxAdminPassword({shell: boxWith(''), mac: newMac()}),
    /no TVHeadend login yet/)
})

test('shell noise is not taken for a password', () => {
  assert.equal(passwordIn('cat: can\'t open file\n'), null)
  assert.equal(passwordIn('\n  abcdefgh23  \n'), 'abcdefgh23')
  assert.equal(passwordIn('short'), null)
})
