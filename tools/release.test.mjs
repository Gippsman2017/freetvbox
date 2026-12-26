import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {readFileSync} from 'node:fs'
import path from 'node:path'
import test from 'node:test'
import {fileURLToPath} from 'node:url'
import {KITS, KIT_DESCRIPTOR_BYTES_LIMIT, KIT_FILE_LIMIT, gameArtName, gameArtPaths, gameArtTag,
  kitDescriptorFor, manifestFor} from './release.mjs'

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const UPDATE_NAME_LIMIT = 31

const artFiles = () => gameArtPaths().map((artPath) => ({
  name: gameArtName(artPath),
  data: readFileSync(path.join(REPO_ROOT, 'ui', 'art', artPath)),
}))

const builtTag = () => {
  execFileSync('sh', ['ui/embed-game-art.sh'], {cwd: REPO_ROOT, stdio: 'ignore'})
  const header = readFileSync(path.join(REPO_ROOT, 'build/generated/game_art_pack_tag.h'), 'utf8')
  return header.match(/GAME_ART_PACK_TAG "(.+)"/)[1]
}

test('an update manifest names its game art pack', () => {
  const files = [{name: 'freetvboxd', data: Buffer.from('build')}]
  assert.equal(JSON.parse(manifestFor({version: '1.2.3', files, gameArt: 'game-art-0a1b2c3d'}))
    .game_art, 'game-art-0a1b2c3d')
  assert.equal(JSON.parse(manifestFor({version: '1.2.3', files})).game_art, undefined)
})

test('game-art kit files are the flat names of the pack list', () => {
  assert.deepEqual(KITS['game-art'].files, gameArtPaths().map((artPath) =>
    artPath.replaceAll('/', '-')))
  assert.ok(KITS['game-art'].files.includes('covers-snake-plate.jpg'))
})

test('the box limits match freetvboxd/kit_manifest.h', () => {
  const header = readFileSync(path.join(REPO_ROOT, 'freetvboxd/kit_manifest.h'), 'utf8')
  assert.equal(Number(header.match(/KIT_FILE_LIMIT (\d+)/)[1]), KIT_FILE_LIMIT)
  assert.equal(Number(header.match(/KIT_DESCRIPTOR_BYTES_LIMIT (\d+)/)[1]),
    KIT_DESCRIPTOR_BYTES_LIMIT)
  assert.ok(KITS['game-art'].files.length <= KIT_FILE_LIMIT)
})

test('game-art names fit the box file-name limit', () => {
  for (const name of KITS['game-art'].files) assert.ok(name.length <= UPDATE_NAME_LIMIT, name)
})

test('the node tag matches the tag that the build compiles in', () => {
  assert.equal(gameArtTag(artFiles()), builtTag())
})

test('a changed art file changes the tag', () => {
  const files = artFiles()
  const changed = files.map((file, index) =>
    index ? file : {...file, data: Buffer.concat([file.data, Buffer.from([0])])})
  assert.notEqual(gameArtTag(changed), gameArtTag(files))
})

test('the game-art descriptor lists every pack file with its size', () => {
  const files = artFiles()
  const tag = gameArtTag(files)
  const descriptor = JSON.parse(kitDescriptorFor({kind: 'game-art', tag, files}))
  assert.equal(descriptor.product, 'freetvbox-game-art')
  assert.equal(descriptor.tag, tag)
  assert.deepEqual(descriptor.files.map(({name}) => name), KITS['game-art'].files)
  assert.ok(descriptor.files.every(({bytes}) => bytes > 0))
  assert.ok(Buffer.byteLength(kitDescriptorFor({kind: 'game-art', tag, files})) <=
    KIT_DESCRIPTOR_BYTES_LIMIT, 'the box reads descriptors up to 40960 bytes')
})
