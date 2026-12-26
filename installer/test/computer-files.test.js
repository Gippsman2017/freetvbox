import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {cleanUpComputer} from '../src/computer-files.js'

const MAC = '0c:56:5c:00:00:01'
const OTHER = '0c:56:5c:00:00:02'
const LOGIN = ['box.json', 'id_ed25519', 'id_ed25519.pub', 'known_hosts']

const computer = ({kept = true} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'computer-files-'))
  const put = (name, text = 'x') => {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text)
  }
  for (const mac of [MAC, OTHER]) {
    const folder = `boxes/${mac.replace(/:/g, '-')}`
    LOGIN.forEach((name) => put(`${folder}/${name}`))
    if (kept) put(`${folder}/kept/20261217100000/settings.txt`, 'my settings')
  }
  put('cache/game-art/game-art-1a2b3c4d/covers-snake-plate.jpg')
  put('cache/game-art/game-art-1a2b3c4d/tiles.jpg.part')
  return {root, put, has: (name) => fs.existsSync(path.join(root, name)),
    all: () => fs.readdirSync(root, {recursive: true}).sort()}
}

const proof = (mac = MAC, by = 'cable') => ({mac, by})

test('with proof the login of that box and the game art go, and a second box keeps its login',
  async () => {
    const {root, has} = computer()
    assert.deepEqual(await cleanUpComputer({mac: MAC, proof: proof(), root}),
      {loginDeleted: true, artDeleted: true, settingsKept: true})
    for (const name of LOGIN) {
      assert.equal(has(`boxes/0c-56-5c-00-00-01/${name}`), false, name)
      assert.equal(has(`boxes/0c-56-5c-00-00-02/${name}`), true, name)
    }
    assert.equal(has('cache'), false)
  })

test('saved settings stay', async () => {
  const {root, has} = computer()
  await cleanUpComputer({mac: MAC, proof: proof(MAC, 'wifi'), root})
  assert.ok(has('boxes/0c-56-5c-00-00-01/kept/20261217100000/settings.txt'))
})

test('without proof for this box nothing is deleted', async () => {
  const {root, all} = computer()
  const before = all()
  for (const wrong of [undefined, null, {}, proof(OTHER), proof(MAC, 'person'), {mac: MAC}]) {
    await assert.rejects(cleanUpComputer({mac: MAC, proof: wrong, root}), /nothing was deleted/)
  }
  await assert.rejects(cleanUpComputer({mac: '../..', proof: proof('../..'), root}),
    /nothing was deleted/)
  assert.deepEqual(all(), before)
})

test('unknown files stay, also the signing keys of a release', async () => {
  const {root, put, has} = computer({kept: false})
  const mine = ['installer-signing.pem', 'update-signing.pem', 'box-root.json',
    'boxes/notes.txt', 'boxes/0c-56-5c-00-00-01/splash-backup/p3.img',
    'boxes/0c-56-5c-00-00-01/my-key.pem', 'cache/mine.txt', 'cache/game-art/keep.jpg',
    'cache/game-art/game-art-1a2b3c4d/installer-signing.pem', 'cache/game-art/other/a.jpg']
  mine.forEach((name) => put(name))
  await cleanUpComputer({mac: MAC, proof: proof(), root})
  assert.deepEqual(mine.filter((name) => !has(name)), [])
})

test('empty folders go, and a computer with no files is no problem', async () => {
  const {root, has} = computer({kept: false})
  await cleanUpComputer({mac: MAC, proof: proof(), root})
  assert.equal(has('boxes/0c-56-5c-00-00-01'), false)
  await cleanUpComputer({mac: OTHER, proof: proof(OTHER), root})
  assert.equal(has('boxes'), false)
  assert.deepEqual(await cleanUpComputer({mac: OTHER, proof: proof(OTHER), root}),
    {loginDeleted: true, artDeleted: true, settingsKept: false})
})
