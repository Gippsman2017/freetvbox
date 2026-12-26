import {createHash, generateKeyPairSync} from 'node:crypto'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {signSums, stampInstallerKey} from '../../tools/installer-signing.mjs'

export const REPO = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
export const SUMS = 'freetvbox-installer-SHA256SUMS.txt'
export const PROGRAMS = ['macos-arm64', 'macos-x64', 'linux-x64', 'linux-arm64', 'windows-x64.exe']
  .map((platform) => `freetvbox-installer-${platform}`)
const newKey = () => generateKeyPairSync('rsa', {modulusLength: 3072})
export const releaseKey = newKey()
export const otherKey = newKey()
export const pem = ({privateKey}) => privateKey.export({format: 'pem', type: 'pkcs8'})

const sha256 = (data) => createHash('sha256').update(data).digest('hex')

export const makeSandbox = () => {
  const sandbox = fs.mkdtempSync(path.join(fs.realpathSync(os.tmpdir()),
    'uninstall-script-'))
  for (const name of ['home', 'temp', 'scripts']) fs.mkdirSync(path.join(sandbox, name))
  const {shellScript, powerShellScript} = stampInstallerKey({publicKey: releaseKey.publicKey,
    shellScript: fs.readFileSync(path.join(REPO, 'install.sh'), 'utf8'),
    powerShellScript: fs.readFileSync(path.join(REPO, 'install.ps1'), 'utf8')})
  const scripts = path.join(sandbox, 'scripts')
  fs.writeFileSync(path.join(scripts, 'install.sh'), shellScript)
  fs.writeFileSync(path.join(scripts, 'install.ps1'), powerShellScript)
  const made = spawnSync(path.join(REPO, 'tools/make-uninstall-scripts.sh'), [scripts, scripts],
    {encoding: 'utf8'})
  if (made.status !== 0) throw new Error(made.stderr)
  return sandbox
}

export const publishRelease = ({sandbox, program, version = '1.0.0', signingKey = releaseKey}) => {
  const directory = path.join(sandbox, 'releases/latest/download')
  const byVersion = path.join(sandbox, 'releases/download', `v${version}`)
  fs.mkdirSync(directory, {recursive: true})
  if (!fs.existsSync(byVersion)) {
    fs.mkdirSync(path.dirname(byVersion), {recursive: true})
    fs.symlinkSync(directory, byVersion)
  }
  const files = Object.fromEntries(PROGRAMS.map((name) => [name, program]))
  for (const name of ['install.sh', 'install.ps1', 'uninstall.sh', 'uninstall.ps1']) {
    files[name] = fs.readFileSync(path.join(sandbox, 'scripts', name))
  }
  for (const [name, data] of Object.entries(files)) fs.writeFileSync(path.join(directory, name), data)
  const sums = `# Freetvbox ${version}\n${Object.entries(files)
    .map(([name, data]) => `${sha256(data)}  ${name}\n`).join('')}`
  fs.writeFileSync(path.join(directory, SUMS), sums)
  fs.writeFileSync(path.join(directory, `${SUMS}.sig`), signSums({sums,
    privateKeyPem: pem(signingKey)}))
  return directory
}

export const filesUnder = (folder) => fs.readdirSync(folder, {recursive: true}).map(String).sort()
