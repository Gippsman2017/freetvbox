import {test, beforeEach} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import {createHash, generateKeyPairSync} from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {embeddedKeys, scriptsHoldKey, signSums, stampInstallerKey} from '../../tools/installer-signing.mjs'

const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const repoScript = path.join(repoRoot, 'install.sh')
const repoPowerShellScript = path.join(repoRoot, 'install.ps1')
const platformAssets = ['macos-arm64', 'macos-x64', 'linux-x64', 'linux-arm64']
  .map((platform) => `freetvbox-installer-${platform}`)
const SUMS = 'freetvbox-installer-SHA256SUMS.txt'
const releaseKey = generateKeyPairSync('rsa', {modulusLength: 3072})
const otherKey = generateKeyPairSync('rsa', {modulusLength: 3072})
const pem = ({privateKey}) => privateKey.export({format: 'pem', type: 'pkcs8'})

let sandbox
let installScript

const keyedScripts = (publicKey) => stampInstallerKey({
  shellScript: fs.readFileSync(repoScript, 'utf8'),
  powerShellScript: fs.readFileSync(repoPowerShellScript, 'utf8'),
  publicKey,
})

beforeEach(() => {
  sandbox = fs.mkdtempSync(path.join(os.tmpdir(), 'install-script-'))
  fs.mkdirSync(path.join(sandbox, 'home'))
  installScript = path.join(sandbox, 'install.sh')
  fs.writeFileSync(installScript, keyedScripts(releaseKey.publicKey).shellScript)
})

const sha256 = (data) => createHash('sha256').update(data).digest('hex')

const publishRelease = ({version, marker, signedVersion = version, signingKey = releaseKey,
  folder = path.join('download', `v${version}`)}) => {
  const directory = path.join(sandbox, 'releases', folder)
  fs.mkdirSync(directory, {recursive: true})
  const program = `#!/bin/sh\necho "${marker} $*"\n`
  const script = fs.readFileSync(installScript)
  fs.writeFileSync(path.join(directory, 'install.sh'), script)
  const lines = platformAssets.map((asset) => {
    fs.writeFileSync(path.join(directory, asset), program)
    return `${sha256(program)}  ${asset}`
  })
  const sums = `# Freetvbox ${signedVersion}\n${[...lines, `${sha256(script)}  install.sh`].join('\n')}\n`
  fs.writeFileSync(path.join(directory, SUMS), sums)
  fs.writeFileSync(path.join(directory, `${SUMS}.sig`),
    signSums({sums, privateKeyPem: pem(signingKey)}))
  return directory
}

const run = ({command, args, version, path: searchPath, shell = '/bin/zsh', withoutSource = false,
  home = path.join(sandbox, 'home')}) => {
  const environment = {
    HOME: home,
    PATH: searchPath ?? process.env.PATH,
    SHELL: shell,
    NO_COLOR: '1',
    FREETVBOX_RELEASES: `file://${path.join(sandbox, 'releases')}`,
    ...(version ? {FREETVBOX_VERSION: version} : {}),
  }
  if (withoutSource) delete environment.FREETVBOX_RELEASES
  return spawnSync(command, args, {env: environment, encoding: 'utf8'})
}

const PERL_SHASUM = '/usr/bin/shasum'

const folderOfTools = ({without = [], stubs: extraStubs = {}}) => {
  const stubs = {...(fs.existsSync(PERL_SHASUM) ? {shasum: `exec ${PERL_SHASUM} "$@"`} : {}),
    ...extraStubs}
  const folder = fs.mkdtempSync(path.join(sandbox, 'tools-'))
  for (const directory of ['/usr/bin', '/bin', '/usr/sbin', '/sbin']) {
    for (const name of fs.readdirSync(directory)) {
      const link = path.join(folder, name)
      if (without.includes(name) || stubs[name] || fs.existsSync(link)) continue
      fs.symlinkSync(path.join(directory, name), link)
    }
  }
  for (const [name, text] of Object.entries(stubs)) {
    fs.writeFileSync(path.join(folder, name), `#!/bin/sh\n${text}\n`, {mode: 0o755})
  }
  return folder
}

const runInstall = (options = {}) =>
  run({command: 'sh', args: [installScript, 'update'], ...options})

const launcherPath = () => path.join(sandbox, 'home', '.local', 'bin', 'freetvbox')
const programDirectory = () => path.join(sandbox, 'home', '.local', 'share', 'freetvbox')
const installedFind = () => run({command: launcherPath(), args: ['find']}).stdout.trim()

test('install keeps the program in the share folder and a launcher in the bin folder', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const result = runInstall({version: '1.0.0'})
  assert.equal(result.status, 0, result.stderr)
  assert.ok(fs.existsSync(path.join(programDirectory(), 'freetvbox-installer')))
  assert.equal(fs.readFileSync(path.join(programDirectory(), 'version'), 'utf8'), '1.0.0\n')
  assert.ok(fs.statSync(launcherPath()).mode & 0o100)
})

test('the launcher passes its arguments to the program', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  runInstall({version: '1.0.0'})
  const result = run({command: launcherPath(), args: ['check', '192.168.1.50']})
  assert.equal(result.stdout.trim(), 'first check 192.168.1.50')
})

test('the launcher keeps calls to the box away from a web proxy', () => {
  const directory = publishRelease({version: '1.0.0', marker: 'first'})
  const program = '#!/bin/sh\necho "[${http_proxy:-}${HTTP_PROXY:-}] [${https_proxy:-}]"\n'
  const sums = fs.readFileSync(path.join(directory, SUMS), 'utf8')
    .replace(/^[0-9a-f]{64}(?= {2}freetvbox-installer-)/gm, sha256(program))
  for (const asset of platformAssets) fs.writeFileSync(path.join(directory, asset), program)
  fs.writeFileSync(path.join(directory, SUMS), sums)
  fs.writeFileSync(path.join(directory, `${SUMS}.sig`), signSums({sums,
    privateKeyPem: pem(releaseKey)}))
  runInstall({version: '1.0.0'})
  const proxy = 'http://proxy.example:3128'
  const {stdout} = spawnSync(launcherPath(), ['find'], {encoding: 'utf8', env: {
    PATH: process.env.PATH, http_proxy: proxy, HTTP_PROXY: proxy, https_proxy: proxy}})
  assert.equal(stdout.trim(), `[] [${proxy}]`)
})

test('the launcher prints its version', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  runInstall({version: '1.0.0'})
  const result = run({command: launcherPath(), args: ['--version']})
  assert.equal(result.stdout.trim(), '1.0.0')
})

test('the first install announces the command and the missing PATH entry for zsh', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const result = runInstall({version: '1.0.0', path: '/usr/bin:/bin'})
  assert.match(result.stdout, /The freetvbox command is now on this computer/)
  assert.match(result.stdout, /Add this line to ~\/\.zprofile:/)
  assert.match(result.stdout, /export PATH="\$HOME\/\.local\/bin:\$PATH"/)
  assert.match(result.stdout, /open a new Terminal window/)
})

test('the install prints no PATH advice when the bin folder is on the PATH', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const binFolder = path.join(sandbox, 'home', '.local', 'bin')
  const result = runInstall({version: '1.0.0', path: `${binFolder}:/usr/bin:/bin`})
  assert.match(result.stdout, /The freetvbox command is now on this computer/)
  assert.doesNotMatch(result.stdout, /PATH/)
})

test('the PATH advice names the profile file of fish and of other shells', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const fish = runInstall({version: '1.0.0', path: '/usr/bin:/bin', shell: '/usr/bin/fish'})
  assert.match(fish.stdout, /config\.fish/)
  assert.match(fish.stdout, /fish_add_path \$HOME\/\.local\/bin/)
  fs.rmSync(path.join(sandbox, 'home', '.local'), {recursive: true})
  const other = runInstall({version: '1.0.0', path: '/usr/bin:/bin', shell: '/bin/dash'})
  assert.match(other.stdout, /~\/\.profile/)
})

test('the install never edits shell files', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  runInstall({version: '1.0.0', path: '/usr/bin:/bin'})
  const names = fs.readdirSync(path.join(sandbox, 'home'))
  assert.deepEqual(names, ['.local'])
})

test('installing again replaces the program and stays quiet about the command', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '1.0.0'})
  const again = runInstall({version: '2.0.0'})
  assert.equal(again.status, 0, again.stderr)
  assert.doesNotMatch(again.stdout, /now on this computer/)
  assert.equal(installedFind(), 'second find')
  assert.equal(run({command: launcherPath(), args: ['--version']}).stdout.trim(), '2.0.0')
})

test('freetvbox update fetches the release and replaces the program', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '1.0.0'})
  const update = run({command: launcherPath(), args: ['update'], version: '2.0.0'})
  assert.equal(update.status, 0, update.stderr)
  assert.equal(run({command: launcherPath(), args: ['--version']}).stdout.trim(), '2.0.0')
  assert.equal(installedFind(), 'second find')
})

test('a damaged download leaves the installed copy alone', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const directory = publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '1.0.0'})
  for (const asset of platformAssets) fs.appendFileSync(path.join(directory, asset), 'x')
  const result = runInstall({version: '2.0.0'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /checksum mismatch/)
  assert.equal(installedFind(), 'first find')
})

test('changed checksums break the signature and install nothing', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const directory = publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '1.0.0'})
  const program = '#!/bin/sh\necho "attacker $*"\n'
  const sums = fs.readFileSync(path.join(directory, SUMS), 'utf8')
  for (const asset of platformAssets) fs.writeFileSync(path.join(directory, asset), program)
  fs.writeFileSync(path.join(directory, SUMS),
    sums.replace(/^[0-9a-f]{64}(?= {2}freetvbox-installer-)/gm, sha256(program)))
  const result = runInstall({version: '2.0.0'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /signature does not match/)
  assert.equal(installedFind(), 'first find')
})

test('a release signed with another key installs nothing', () => {
  publishRelease({version: '1.0.0', marker: 'first', signingKey: otherKey})
  const result = runInstall({version: '1.0.0'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /signature does not match/)
  assert.equal(fs.existsSync(programDirectory()), false)
})

test('a release with no signature installs nothing', () => {
  const directory = publishRelease({version: '1.0.0', marker: 'first'})
  fs.rmSync(path.join(directory, `${SUMS}.sig`))
  const result = runInstall({version: '1.0.0'})
  assert.notEqual(result.status, 0)
  assert.equal(fs.existsSync(programDirectory()), false)
})

test('the signature is checked without openssl', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const tools = folderOfTools({without: ['openssl']})
  const result = runInstall({version: '1.0.0', path: tools})
  assert.equal(result.status, 0, result.stderr)
  assert.equal(installedFind(), 'first find')
})

test('without openssl, a release signed with another key installs nothing', () => {
  publishRelease({version: '1.0.0', marker: 'first', signingKey: otherKey})
  const result = runInstall({version: '1.0.0', path: folderOfTools({without: ['openssl']})})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /signature does not match/)
  assert.equal(fs.existsSync(programDirectory()), false)
})

test('without openssl, changed checksums and damaged signatures install nothing', () => {
  const directory = publishRelease({version: '1.0.0', marker: 'first'})
  const tools = folderOfTools({without: ['openssl']})
  const sums = fs.readFileSync(path.join(directory, SUMS))
  const signature = fs.readFileSync(path.join(directory, `${SUMS}.sig`))
  const refuses = () => {
    const result = runInstall({version: '1.0.0', path: tools})
    assert.notEqual(result.status, 0)
    assert.match(result.stderr, /signature does not match/)
  }
  fs.appendFileSync(path.join(directory, SUMS), '\n')
  refuses()
  fs.writeFileSync(path.join(directory, SUMS), sums)
  const lastByteChanged = Buffer.from(signature)
  lastByteChanged[lastByteChanged.length - 1] ^= 1
  const damaged = [lastByteChanged, signature.subarray(1), Buffer.alloc(0), Buffer.alloc(384),
    Buffer.alloc(384, 255), Buffer.concat([signature, Buffer.alloc(1)])]
  for (const data of damaged) {
    fs.writeFileSync(path.join(directory, `${SUMS}.sig`), data)
    refuses()
  }
  assert.equal(fs.existsSync(programDirectory()), false)
})

test('a computer with no way to check signatures is refused', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const result = runInstall({version: '1.0.0',
    path: folderOfTools({without: ['openssl', 'od']})})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /cannot check the download signature/)
  assert.equal(fs.existsSync(programDirectory()), false)
})

test('an old macOS, a 32-bit Linux and an unknown system are refused with the reason', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const refusal = (stubs) => {
    const result = runInstall({version: '1.0.0', path: folderOfTools({stubs})})
    assert.notEqual(result.status, 0)
    assert.equal(fs.existsSync(programDirectory()), false)
    return result.stderr
  }
  const uname = (system, machine) => `[ "$1" = -s ] && echo ${system} || echo ${machine}`
  assert.match(refusal({uname: uname('Darwin', 'x86_64'), sw_vers: 'echo 12.7.6'}),
    /runs macOS 12\.7\.6, and the installer needs macOS 13 or newer/)
  assert.match(refusal({uname: uname('Linux', 'armv7l')}), /32-bit Linux \(armv7l\)/)
  assert.match(refusal({uname: uname('Linux', 'riscv64')}), /processor \(riscv64\)/)
  assert.match(refusal({uname: uname('FreeBSD', 'amd64')}), /\(FreeBSD\) is not supported/)
})

test('a home folder with a space, an accent and an apostrophe works', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const home = path.join(sandbox, "José O'Brien home")
  fs.mkdirSync(home)
  const result = runInstall({version: '1.0.0', home})
  assert.equal(result.status, 0, result.stderr)
  const launcher = path.join(home, '.local', 'bin', 'freetvbox')
  assert.equal(run({command: launcher, args: ['find'], home}).stdout.trim(), 'first find')
  assert.equal(run({command: launcher, args: ['--version'], home}).stdout.trim(), '1.0.0')
})

test('a folder that cannot be written stops the install with the folder name',
  {skip: process.getuid?.() === 0 && 'root writes everywhere'}, () => {
    publishRelease({version: '1.0.0', marker: 'first'})
    fs.chmodSync(path.join(sandbox, 'home'), 0o500)
    const result = runInstall({version: '1.0.0'})
    fs.chmodSync(path.join(sandbox, 'home'), 0o700)
    assert.notEqual(result.status, 0)
    assert.match(result.stderr, /could not be saved in .*\.local\/share\/freetvbox/)
    assert.match(result.stderr, /disk is not full/)
  })

test('another freetvbox command that is first on the PATH is named', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const tools = folderOfTools({stubs: {freetvbox: 'echo old'}})
  const result = runInstall({version: '1.0.0', path: tools})
  assert.equal(result.status, 0, result.stderr)
  assert.ok(result.stdout.includes(
    `Another freetvbox command is first on your PATH: ${path.join(tools, 'freetvbox')}`))
})

test('a copy of the script with no key refuses to install', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  const unkeyed = path.join(sandbox, 'unkeyed.sh')
  fs.writeFileSync(unkeyed, fs.readFileSync(repoScript, 'utf8')
    .replace(/^INSTALLER_KEY='[^']*'$/m, "INSTALLER_KEY=''"))
  const result = run({command: 'sh', args: [unkeyed, 'update'], version: '1.0.0'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /has no signing key/)
})

test('signed files from an older release cannot stand in for a newer one', () => {
  publishRelease({version: '2.0.0', marker: 'replayed', signedVersion: '1.0.0'})
  const result = runInstall({version: '2.0.0'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /for version 1\.0\.0, not 2\.0\.0/)
})

test('freetvbox update refuses a latest release older than the installed version', () => {
  publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '2.0.0'})
  publishRelease({version: '1.0.0', marker: 'first', folder: path.join('latest', 'download')})
  const update = run({command: launcherPath(), args: ['update']})
  assert.notEqual(update.status, 0)
  assert.match(update.stderr, /older than the installed version \(2\.0\.0\)/)
  assert.equal(installedFind(), 'second find')
})

test('freetvbox update runs the verified script saved at install, not one from the network', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  runInstall({version: '1.0.0'})
  const saved = path.join(programDirectory(), 'install.sh')
  assert.equal(fs.readFileSync(saved, 'utf8'), fs.readFileSync(installScript, 'utf8'))
  const launcher = fs.readFileSync(launcherPath(), 'utf8')
  assert.match(launcher, /exec sh "\$program_dir\/install\.sh" update/)
  assert.doesNotMatch(launcher, /curl|wget|raw\/main/)
})

test('the version file holds the version of the downloaded release', () => {
  publishRelease({version: '1.2.3', marker: 'first'})
  runInstall({version: 'v1.2.3'})
  assert.equal(fs.readFileSync(path.join(programDirectory(), 'version'), 'utf8'), '1.2.3\n')
})

test('freetvbox update reuses the release source saved at install', () => {
  publishRelease({version: '1.0.0', marker: 'first'})
  publishRelease({version: '2.0.0', marker: 'second'})
  runInstall({version: '1.0.0'})
  assert.ok(fs.existsSync(path.join(programDirectory(), 'releases')))
  const update = run({command: launcherPath(), args: ['update'], version: '2.0.0', withoutSource: true})
  assert.equal(update.status, 0, update.stderr)
  assert.equal(installedFind(), 'second find')
})

test('install.sh and install.ps1 hold the same installer key, or neither holds one', () => {
  const shellScript = fs.readFileSync(repoScript, 'utf8')
  const powerShellScript = fs.readFileSync(repoPowerShellScript, 'utf8')
  const embedded = embeddedKeys({shellScript, powerShellScript})
  if (!embedded.spki) {
    assert.deepEqual(embedded, {spki: '', modulus: '', exponent: ''})
    return
  }
  const publicKey = `-----BEGIN PUBLIC KEY-----\n${embedded.spki}\n-----END PUBLIC KEY-----\n`
  assert.ok(scriptsHoldKey({shellScript, powerShellScript, publicKey}))
})

test('stamping a key fills both scripts with the same key', () => {
  const stamped = keyedScripts(releaseKey.publicKey)
  assert.ok(scriptsHoldKey({...stamped, publicKey: releaseKey.publicKey}))
  assert.ok(!scriptsHoldKey({...stamped, publicKey: otherKey.publicKey}))
})
