import {build} from 'esbuild'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {parseArgs} from 'node:util'
import {embeddedPayloadModule, missingPayloadFiles, UPDATE_KEY_FILE}
  from '../../installer/src/payload.js'

const appRoot = path.dirname(path.dirname(fileURLToPath(import.meta.url)))
const repoRoot = path.dirname(appRoot)
const distDir = path.join(appRoot, 'dist')
const workDir = path.join(appRoot, 'build', 'bundle')

const main = async () => {
  const {values} = parseArgs({options: {'no-payload': {type: 'boolean'}}})
  await fs.rm(distDir, {recursive: true, force: true})
  await fs.mkdir(distDir, {recursive: true})
  await fs.mkdir(workDir, {recursive: true})
  const payloadModule = values['no-payload'] ? null : await writePayloadModule()
  const version = payloadModule
    ? await payloadVersion(payloadModule)
    : process.env.VERSION || await freetvboxdVersion()
  await bundleMain({version, payloadModule})
  await bundleRenderer()
  await fs.copyFile(path.join(appRoot, 'src', 'preload.cjs'), path.join(distDir, 'preload.cjs'))
  await fs.writeFile(path.join(appRoot, 'build', 'version.txt'), `${version}\n`)
  console.log(`Bundled Freetvbox Installer ${version}${payloadModule ? '' : ' without a payload'}`)
}

const freetvboxdVersion = async () => {
  const source = await fs.readFile(path.join(repoRoot, 'freetvboxd', 'freetvboxd.c'), 'utf8')
  const version = /^#define FREETVBOXD_VERSION "(.*)"/m.exec(source)?.[1]
  if (!version) throw new Error('No FREETVBOXD_VERSION in freetvboxd/freetvboxd.c; set VERSION.')
  return version
}

const writePayloadModule = async () => {
  const target = path.join(workDir, 'payload-embedded.js')
  if (process.env.FREETVBOX_PAYLOAD_MODULE) {
    await fs.copyFile(process.env.FREETVBOX_PAYLOAD_MODULE, target)
    return target
  }
  const root = process.env.FREETVBOX_PAYLOAD || path.join(repoRoot, 'installer', 'payload')
  const manifest = JSON.parse(await fs.readFile(path.join(root, 'manifest.json'), 'utf8')
    .catch(() => { throw missingPayload(root) }))
  const missing = missingPayloadFiles(manifest)
  if (missing.length) throw new Error(`The payload lacks ${missing.join(', ')}.`)
  if (!manifest.files[UPDATE_KEY_FILE]) {
    throw new Error('The payload has no update key, so boxes would never update.')
  }
  const files = Object.fromEntries(await Promise.all(Object.keys(manifest.files)
    .map(async (name) => [name, await fs.readFile(path.join(root, name))])))
  await fs.writeFile(target, embeddedPayloadModule({manifest, files}))
  return target
}

const payloadVersion = async (payloadModule) => {
  const text = await fs.readFile(payloadModule, 'utf8')
  const {manifest} = JSON.parse(text.slice(text.indexOf('{'), text.lastIndexOf('}') + 1))
  if (!manifest.version) {
    throw new Error('The payload has no version; rebuild it with installer/scripts/build-payload.sh.')
  }
  const expected = process.env.VERSION
  if (expected && expected !== manifest.version) {
    throw new Error(`The payload is version ${manifest.version}, not ${expected}.`)
  }
  console.log(`Payload ${manifest.version}, built ${manifest.built}`)
  return manifest.version
}

const missingPayload = (root) =>
  new Error(`No payload in ${root}; run installer/scripts/build-payload.sh.`)

const bundleMain = async ({version, payloadModule}) => {
  const entry = path.join(workDir, 'entry.js')
  const imports = [payloadModule, path.join(appRoot, 'src', 'main.js')].filter(Boolean)
    .map((file) => relativeSpecifier({from: workDir, to: file}))
  await fs.writeFile(entry, imports.map((file) => `import ${JSON.stringify(file)}\n`).join(''))
  await build({
    entryPoints: [entry],
    outfile: path.join(distDir, 'main.mjs'),
    bundle: true,
    platform: 'node',
    format: 'esm',
    target: 'node22',
    external: ['electron'],
    define: {APP_VERSION: JSON.stringify(version)},
    banner: {js: "import {createRequire as freetvboxCreateRequire} from 'node:module'; " +
      'const require = freetvboxCreateRequire(import.meta.url);'},
    legalComments: 'none',
    logLevel: 'warning'
  })
}

const bundleRenderer = async () => {
  const source = path.join(appRoot, 'src', 'renderer')
  const target = path.join(distDir, 'renderer')
  await fs.mkdir(target, {recursive: true})
  await build({
    entryPoints: [path.join(source, 'app.js')],
    outfile: path.join(target, 'app.js'),
    bundle: true,
    platform: 'browser',
    format: 'esm',
    target: 'chrome140',
    legalComments: 'none',
    logLevel: 'warning'
  })
  await fs.copyFile(path.join(source, 'index.html'), path.join(target, 'index.html'))
  await fs.copyFile(path.join(source, 'styles.css'), path.join(target, 'styles.css'))
  await fs.cp(path.join(source, 'fonts'), path.join(target, 'fonts'), {recursive: true})
  await fs.cp(path.join(source, 'audio'), path.join(target, 'audio'), {recursive: true})
}

const relativeSpecifier = ({from, to}) =>
  `./${path.relative(from, to).split(path.sep).join('/')}`

await main()
