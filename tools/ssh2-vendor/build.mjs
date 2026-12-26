import {build} from 'esbuild'
import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const here = path.dirname(fileURLToPath(import.meta.url))
const modules = path.join(here, 'node_modules')
const target = path.join(here, '..', '..', 'installer', 'vendor', 'ssh2')
const LEFT_OUT = /\.node$|^cpu-features$/
const WASM_FILE = /\/crypto\/poly1305\.js$/

const main = async () => {
  const expected = await readJson('expected.json')
  await checkPackages(expected.packages)
  const files = await bundleFiles(Object.keys(expected.packages))
  const changed = Object.entries(files)
    .filter(([name, data]) => sha256(data) !== expected.files[name])
    .map(([name, data]) => `${name} is ${sha256(data)}, not ${expected.files[name]}`)
  if (changed.length) throw new Error(`Nothing was written: ${changed.join('; ')}`)
  for (const [name, data] of Object.entries(files)) await fs.writeFile(path.join(target, name), data)
  console.log(`Bundled ${Object.keys(expected.packages).join(', ')}; every hash matches`)
}

const checkPackages = async (packages) => {
  const {packages: locked} = await readJson('package-lock.json')
  for (const [name, integrity] of Object.entries(packages)) {
    const found = locked[`node_modules/${name}`]?.integrity
    if (found !== integrity) throw new Error(`${name} has the hash ${found}, not ${integrity}`)
  }
}

const bundleFiles = async (packages) => {
  const {metafile, outputFiles} = await build({
    entryPoints: [path.join(modules, 'ssh2', 'lib', 'index.js')],
    outfile: path.join(target, 'ssh2.cjs'),
    absWorkingDir: here,
    bundle: true,
    platform: 'node',
    format: 'cjs',
    target: 'node22',
    legalComments: 'inline',
    metafile: true,
    write: false,
    plugins: [withoutBinaries],
  })
  const names = [...new Set(Object.keys(metafile.inputs)
    .map((file) => /^node_modules\/([^/]+)/.exec(file)?.[1]).filter(Boolean))].sort()
  if (names.join() !== [...packages].sort().join()) {
    throw new Error(`The bundle holds ${names.join(', ')}`)
  }
  const licences = await Promise.all(names.map(licenceOf))
  return {'ssh2.cjs': outputFiles[0].contents, LICENSE: `${licences.join('\n\n')}\n`}
}

const withoutBinaries = {
  name: 'without-binaries',
  setup: ({onResolve, onLoad}) => {
    onResolve({filter: LEFT_OUT}, ({path: name}) => ({path: name, namespace: 'absent'}))
    onLoad({filter: /.*/, namespace: 'absent'}, ({path: name}) =>
      ({contents: `throw new Error(${JSON.stringify(`${name} is not bundled`)})`}))
    onLoad({filter: WASM_FILE}, () => ({contents: UNUSED_POLY1305}))
  },
}

const UNUSED_POLY1305 = `module.exports = async () => ({
  _malloc: () => 0,
  cwrap: () => () => { throw new Error('poly1305 is not bundled') },
})`

const licenceOf = async (name) => {
  const folder = path.join(modules, name)
  const {version} = JSON.parse(await fs.readFile(path.join(folder, 'package.json'), 'utf8'))
  const file = (await fs.readdir(folder)).find((entry) => /^licen[cs]e/i.test(entry))
  if (!file) throw new Error(`${name} has no licence file.`)
  const text = await fs.readFile(path.join(folder, file), 'utf8')
  return `${name} ${version}\n\n${text.trim()}`
}

const readJson = async (name) => JSON.parse(await fs.readFile(path.join(here, name), 'utf8'))

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex')

await main()
