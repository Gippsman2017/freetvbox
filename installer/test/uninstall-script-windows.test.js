import {test, beforeEach, afterEach} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import {REPO, PROGRAMS, otherKey, makeSandbox, publishRelease, filesUnder} from './release-fixtures.js'

const skip = spawnSync('pwsh', ['-NoProfile', '-Command', 'exit 0']).status !== 0 &&
  'PowerShell is not here'
const PROGRAM = `#!/bin/sh
[ "$1" = --help ] && exit 0
echo "ran: $* once=$FREETVBOX_RUN_ONCE proxy=[$HTTP_PROXY]"
exit \${STUB_EXIT:-0}
`
const LOCAL_DOWNLOADS = `
function Invoke-WebRequest([string]$Uri, [string]$OutFile, [switch]$UseBasicParsing) {
  Copy-Item (Join-Path $env:STUB_DOWNLOADS ($Uri -split '/')[-1]) $OutFile
  chmod +x $OutFile
}
`
const NO_REGISTRY = `$Key = New-Object PSObject
    $Key | Add-Member ScriptMethod GetValueNames { @() }
    $Key | Add-Member ScriptMethod SetValue { [Console]::WriteLine("Path set to $($args[1]) as $($args[2])") }
    $Key | Add-Member ScriptMethod Dispose { }
    return $Key`
let sandbox

beforeEach(() => { sandbox = makeSandbox() })
afterEach(() => fs.rmSync(sandbox, {recursive: true, force: true}))

const run = ({name = 'uninstall.ps1', args, env = {}}) => {
  const file = path.join(sandbox, 'scripts', name)
  const line = args
    ? `& ([scriptblock]::Create((Get-Content -Raw '${file}'))) ${args}`
    : `Get-Content -Raw '${file}' | Invoke-Expression`
  return spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-Command', `${LOCAL_DOWNLOADS}\n${line}`],
    {encoding: 'utf8', input: '', env: {PATH: process.env.PATH, NO_COLOR: '1',
      HOME: path.join(sandbox, 'home'), TMPDIR: path.join(sandbox, 'temp'),
      LOCALAPPDATA: path.join(sandbox, 'local'), HTTP_PROXY: 'http://proxy.example',
      POWERSHELL_TELEMETRY_OPTOUT: '1', DOTNET_EnableDiagnostics: '0',
      FREETVBOX_RELEASES: 'https://releases.invalid',
      STUB_DOWNLOADS: path.join(sandbox, 'releases/latest/download'), ...env}})
}

const nothingLeft = () => {
  assert.equal(fs.existsSync(path.join(sandbox, 'local')), false)
  for (const folder of ['home', 'temp']) {
    const ours = filesUnder(path.join(sandbox, folder)).filter((name) => /freetvbox/i.test(name))
    assert.deepEqual(ours, [])
  }
}

test('one PowerShell line uninstalls and leaves nothing on the computer', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM})
  const result = run({})
  assert.equal(result.status, 0, result.stderr)
  assert.match(result.stdout, /Freetvbox uninstaller/)
  assert.match(result.stdout, /^ran: uninstall once=1 proxy=\[\]$/m)
  nothingLeft()
})

test('PowerShell options reach the uninstall, from both scripts', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM})
  assert.match(run({args: '192.168.1.40 --yes --keep-recordings'}).stdout,
    /^ran: uninstall 192\.168\.1\.40 --yes --keep-recordings /m)
  assert.match(run({name: 'install.ps1', args: 'uninstall --yes'}).stdout, /^ran: uninstall --yes /m)
  nothingLeft()
})

test('a failed uninstall fails the PowerShell line and leaves nothing', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM})
  const result = run({env: {STUB_EXIT: '7'}})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /exit code 7/)
  nothingLeft()
})

test('PowerShell: a bad signature and a damaged download change nothing', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM, signingKey: otherKey})
  const forged = run({})
  assert.notEqual(forged.status, 0)
  assert.match(forged.stdout, /signature does not match, so nothing was changed/)
  const directory = publishRelease({sandbox, program: PROGRAM})
  for (const name of PROGRAMS) fs.appendFileSync(path.join(directory, name), 'x')
  const damaged = run({})
  assert.notEqual(damaged.status, 0)
  assert.match(damaged.stdout, /checksum mismatch/)
  for (const {stdout} of [forged, damaged]) assert.doesNotMatch(stdout, /^ran:/m)
  nothingLeft()
})

test('PowerShell: a temporary folder that starts no programs is no dead end', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM.replace('[ "$1" = --help ]',
    `case "$0" in */temp/*) exit 126 ;; esac\n[ "$1" = --help ]`)})
  const result = run({})
  assert.equal(result.status, 0, result.stderr)
  assert.equal(result.stdout.match(/^ran:/gm).length, 1)
  nothingLeft()
})

test('PowerShell: a program that starts nowhere stops with the reason', {skip}, () => {
  publishRelease({sandbox, program: '#!/bin/sh\nexit 126\n'})
  const result = run({})
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /did not start the uninstaller\. Nothing was changed/)
  nothingLeft()
})

test('install.ps1 keeps the text and the type of the user Path', {skip}, () => {
  const {status, stdout, stderr} = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-File',
    path.join(REPO, 'installer/test/windows/path-stand-in.ps1'), path.join(REPO, 'install.ps1')],
  {encoding: 'utf8'})
  assert.equal(status, 0, stdout + stderr)
  assert.match(stdout, /All Path cases passed\./)
})

test('install.ps1 update still saves the command', {skip}, () => {
  publishRelease({sandbox, program: PROGRAM})
  const script = path.join(sandbox, 'scripts/install.ps1')
  const opener = 'return [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($KeyPath)'
  const text = fs.readFileSync(script, 'utf8')
  assert.ok(text.includes(opener))
  fs.writeFileSync(script, text.replace(opener, () => NO_REGISTRY))
  const result = run({name: 'install.ps1', args: 'update'})
  assert.equal(result.status, 0, result.stderr)
  assert.match(result.stdout, /^Path set to .*local\/freetvbox as ExpandString$/m)
  assert.deepEqual(filesUnder(path.join(sandbox, 'local/freetvbox')).filter((name) =>
    name !== 'releases.txt'), ['freetvbox-installer.exe', 'freetvbox.cmd', 'install.ps1', 'version.txt'])
})
