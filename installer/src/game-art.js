import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {STATE_ROOT} from './state.js'
import {copyFiles} from './fast-copy.js'
import {chooseSource, fetchText, signedBy} from './kit-source.js'

export const GAME_ART_PRODUCT = 'freetvbox-game-art'
export const GAME_ART_ROOT = '/tmp/sda1/freetvbox/game-art'
export const GAME_ART_STAGING = '/tmp/sda1/freetvbox/game-art-installer'
export const DEFAULT_CACHE_DIR = path.join(STATE_ROOT, 'cache', 'game-art')

const TAG_PATTERN = /^game-art-[0-9a-f]{8}$/
const NAME_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]{0,30}$/
const SHA256_PATTERN = /^[0-9a-f]{64}$/
const FILE_LIMIT = 160
const FILE_BYTES_LIMIT = 2 * 1024 * 1024
const FILE_TIMEOUT_MS = 60000

export const installGameArt = async ({shell, tag, updateKeyHex, source, env = process.env,
  cacheDir = DEFAULT_CACHE_DIR, fetchImpl = fetch, receiver, ui}) => {
  if (!updateKeyHex) return {skipped: 'no-update-key'}
  if (!TAG_PATTERN.test(tag || '')) return {skipped: 'no-tag'}
  if (await packOnBox({shell, tag})) return {installed: tag, kept: true}
  const base = await chooseSource({shell, source, env})
  const pack = await fetchVerifiedPack({base, tag, updateKeyHex, fetchImpl}).catch(() => null)
  if (!pack) return {skipped: 'offline'}
  const files = await fetchPackFiles({base, pack, cacheDir, fetchImpl}).catch(() => null)
  if (!files) return {skipped: 'download-failed'}
  const placed = await uploadPack({shell, pack, files, receiver, ui}).then(() => true, () => false)
  return placed ? {installed: tag} : {skipped: 'upload-failed'}
}

export const verifyGameArt = ({descriptor, signatureHex, updateKeyHex, tag}) => {
  if (!signedBy({text: descriptor, signatureHex, updateKeyHex})) return null
  const pack = JSON.parse(descriptor)
  const files = pack.files || []
  const names = files.map(({name}) => name)
  const wellFormed = files.every(({name, sha256, bytes}) => NAME_PATTERN.test(name || '') &&
    name !== 'kit.tag' && SHA256_PATTERN.test(sha256 || '') && Number.isInteger(bytes) &&
    bytes > 0 && bytes <= FILE_BYTES_LIMIT)
  const sized = files.length > 0 && files.length <= FILE_LIMIT &&
    new Set(names).size === names.length
  const valid = pack.product === GAME_ART_PRODUCT && pack.tag === tag && sized && wellFormed
  return valid ? pack : null
}

export const fetchPackFiles = async ({base, pack, cacheDir, fetchImpl}) => {
  const folder = path.join(cacheDir, pack.tag)
  await fs.mkdir(folder, {recursive: true})
  const files = {}
  for (const file of pack.files) {
    files[file.name] = await cachedFile({folder, file}) ||
      await downloadFile({base, tag: pack.tag, folder, file, fetchImpl})
  }
  return files
}

export const finishPackCommand = ({tag}) => [
  `chmod 755 ${GAME_ART_STAGING}`,
  'sync',
  `mkdir -p ${GAME_ART_ROOT}`,
  `rm -rf ${GAME_ART_ROOT}/${tag}`,
  `mv ${GAME_ART_STAGING} ${GAME_ART_ROOT}/${tag}`,
  'sync',
].join(' && ')

const packOnBox = async ({shell, tag}) => {
  const {output} = await shell.run(`cat ${GAME_ART_ROOT}/${tag}/kit.tag 2>/dev/null`)
  return output.trim() === tag
}

const fetchVerifiedPack = async ({base, tag, updateKeyHex, fetchImpl}) => {
  const descriptor = await fetchText({url: `${base}/download/${tag}/game-art.json`, fetchImpl})
  const signatureHex = await fetchText({url: `${base}/download/${tag}/game-art.sig`, fetchImpl})
  return verifyGameArt({descriptor, signatureHex, updateKeyHex, tag})
}

const cachedFile = async ({folder, file}) => {
  const data = await fs.readFile(path.join(folder, file.name)).catch(() => null)
  return data && matches({data, file}) ? data : null
}

const downloadFile = async ({base, tag, folder, file, fetchImpl}) => {
  const url = `${base}/download/${tag}/${file.name}`
  const response = await fetchImpl(url, {signal: AbortSignal.timeout(FILE_TIMEOUT_MS)})
  if (!response.ok) throw new Error(`${url}: ${response.status}`)
  const data = Buffer.from(await response.arrayBuffer())
  if (!matches({data, file})) throw new Error(`${file.name} does not match the signed pack`)
  const partial = path.join(folder, `${file.name}.part`)
  await fs.writeFile(partial, data)
  await fs.rename(partial, path.join(folder, file.name))
  return data
}

const matches = ({data, file}) => data.length === file.bytes &&
  crypto.createHash('sha256').update(data).digest('hex') === file.sha256

const uploadPack = async ({shell, pack, files, receiver, ui}) => {
  const prepared = await shell.run(`rm -rf ${GAME_ART_STAGING} && mkdir -p ${GAME_ART_STAGING}`)
  if (prepared.code !== 0) throw new Error('Could not make a folder for the game art on the box.')
  const wanted = [...pack.files.map(({name}) => ({data: files[name], name})),
    {data: Buffer.from(`${pack.tag}\n`), name: 'kit.tag'}]
  await copyFiles({shell, receiver, ui, files: wanted.map(({data, name}) =>
    ({data, path: `${GAME_ART_STAGING}/${name}`, mode: '644'}))})
  const finished = await shell.run(finishPackCommand({tag: pack.tag}))
  if (finished.code !== 0) throw new Error('Could not move the game art into place on the box.')
}
