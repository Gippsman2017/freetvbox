import {test, beforeEach} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {bootstrapCommand} from '../src/alpine.js'

const bootstrapScript = path.resolve(path.dirname(fileURLToPath(import.meta.url)),
  '../../alpine/bootstrap-alpine.sh')

let sandbox

beforeEach(() => {
  sandbox = fs.mkdtempSync(path.join(os.tmpdir(), 'alpine-bootstrap-'))
})

const fakeApk = `#!/bin/sh
echo "SSL_CERT_FILE=$SSL_CERT_FILE $*" >> "$APK_CALLS"
root=""
network=yes
command=""
while [ $# -gt 0 ]; do
  case "$1" in
    --root) root=$2; shift ;;
    --version) echo "apk-tools 3"; exit 0 ;;
    --no-network) network="" ;;
    update|upgrade|add|audit|fix) command=\${command:-$1} ;;
  esac
  shift
done
if [ "$command" = audit ]; then echo "$FAKE_AUDIT"; exit 0; fi
if [ -z "$network" ]; then exit $FAKE_MISSING; fi
grep -q "$FAILING_MIRROR" "$root/etc/apk/repositories" && exit 1
[ "$command" = "$FAILING_COMMAND" ] && { echo "ERROR: broken package"; exit 1; }
mkdir -p "$root/usr/bin" "$root/lib/apk/db"
touch "$root/lib/apk/db/installed"
printf '#!/bin/sh\\n' > "$root/usr/bin/tvheadend"
chmod 755 "$root/usr/bin/tvheadend"
echo 3.25.0 > "$root/etc/alpine-release"
`

const packApk = ({name, files}) => {
  const tree = path.join(sandbox, `tree-${name}`)
  for (const [file, {text, mode = 0o644}] of Object.entries(files)) {
    fs.mkdirSync(path.dirname(path.join(tree, file)), {recursive: true})
    fs.writeFileSync(path.join(tree, file), text, {mode})
  }
  const archive = path.join(sandbox, 'shipped', `${name}.apk`)
  fs.mkdirSync(path.dirname(archive), {recursive: true})
  const packed = spawnSync('tar', ['czf', archive, '-C', tree, '.'])
  assert.equal(packed.status, 0, String(packed.stderr))
}

const shipPackages = () => {
  packApk({name: 'apk-tools-static', files: {'sbin/apk.static': {text: fakeApk, mode: 0o755}}})
  packApk({name: 'alpine-keys', files: {'etc/apk/keys/alpine.rsa.pub': {text: 'key\n'}}})
  packApk({name: 'ca-certificates-bundle',
    files: {'etc/ssl/certs/ca-certificates.crt': {text: 'certificates\n'}}})
}

const COMPUTER_EPOCH = 1797656767

const fakeDate = `#!/bin/sh
case "$*" in
  +%s) cat "$FAKE_CLOCK" ;;
  "-u -s $COMPUTER_UTC") [ "$FAKE_SET_FORM" = text ] && echo $COMPUTER_EPOCH > "$FAKE_CLOCK" ;;
  "-u $COMPUTER_STAMP") [ "$FAKE_SET_FORM" = stamp ] && echo $COMPUTER_EPOCH > "$FAKE_CLOCK" ;;
esac
exit 0
`

const runBootstrap = ({failingMirror = 'none', failingCommand = 'none', audit = '',
  missing = false, clock} = {}) => {
  const fakeBin = path.join(sandbox, 'bin')
  fs.mkdirSync(fakeBin, {recursive: true})
  fs.writeFileSync(path.join(fakeBin, 'date'), fakeDate, {mode: 0o755})
  fs.writeFileSync(path.join(sandbox, 'clock'), `${clock?.box ?? COMPUTER_EPOCH}\n`)
  return spawnSync('sh', [bootstrapScript], {
    encoding: 'utf8',
    env: {
      PATH: `${fakeBin}:${process.env.PATH}`,
      ALPINE_ROOT: path.join(sandbox, 'root'),
      BOOTSTRAP_WORK: path.join(sandbox, 'work'),
      BOOTSTRAP_PACKAGES: path.join(sandbox, 'shipped'),
      APK_CALLS: path.join(sandbox, 'apk-calls'),
      FAILING_MIRROR: failingMirror,
      FAILING_COMMAND: failingCommand,
      FAKE_AUDIT: audit,
      FAKE_MISSING: missing ? '1' : '0',
      FAKE_CLOCK: path.join(sandbox, 'clock'),
      FAKE_SET_FORM: clock?.form ?? 'none',
      ...(clock ? {COMPUTER_EPOCH: String(COMPUTER_EPOCH), COMPUTER_UTC: '2026-12-19 05:06:07',
        COMPUTER_STAMP: '121905062026.07'} : {}),
    },
  })
}

const boxClock = () => Number(fs.readFileSync(path.join(sandbox, 'clock'), 'utf8'))

const apkCalls = () => fs.readFileSync(path.join(sandbox, 'apk-calls'), 'utf8').trim().split('\n')
const repositories = () => fs.readFileSync(path.join(sandbox, 'root/etc/apk/repositories'), 'utf8')

test('the bootstrap uses HTTPS mirrors and never turns off signature checks', () => {
  const script = fs.readFileSync(bootstrapScript, 'utf8')
  assert.doesNotMatch(script, /http:\/\//)
  assert.doesNotMatch(script, /allow-untrusted/)
  assert.doesNotMatch(script, /wget/)
})

test('apk runs with the shipped keys and the shipped certificate bundle', () => {
  shipPackages()
  const result = runBootstrap()
  assert.equal(result.status, 0, result.stdout)
  assert.match(result.stdout, /BOOTSTRAP DONE 3\.25\.0/)
  const bundle = path.join(sandbox, 'work/etc/ssl/certs/ca-certificates.crt')
  const installCall = apkCalls().find((call) => call.includes('--initdb'))
  assert.ok(installCall.startsWith(`SSL_CERT_FILE=${bundle} `))
  assert.match(installCall, new RegExp(`--keys-dir ${path.join(sandbox, 'root/etc/apk/keys')}`))
  assert.doesNotMatch(installCall, /allow-untrusted/)
  assert.ok(fs.existsSync(path.join(sandbox, 'root/etc/apk/keys/alpine.rsa.pub')))
  assert.match(repositories(), /^https:\/\/dl-cdn\.alpinelinux\.org\/alpine\/v3\.25\/main$/m)
})

test('a failed mirror moves the bootstrap on to the next HTTPS mirror', () => {
  shipPackages()
  const result = runBootstrap({failingMirror: 'dl-cdn'})
  assert.equal(result.status, 0, result.stdout)
  assert.match(result.stdout, /MIRROR https:\/\/dl-cdn\.alpinelinux\.org\/alpine failed/)
  assert.match(repositories(), /^https:\/\/mirror\.aarnet\.edu\.au\/pub\/alpine\/v3\.25\/main$/m)
})

test('the bootstrap stops when every mirror fails', () => {
  shipPackages()
  const result = runBootstrap({failingMirror: 'https'})
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /STOP no Alpine mirror worked over HTTPS/)
})

const shipToInstalledBox = () => {
  shipPackages()
  assert.equal(runBootstrap().status, 0)
  fs.rmSync(path.join(sandbox, 'apk-calls'))
}

test('a repair with no mirror keeps the installed packages and says they were not updated', () => {
  shipToInstalledBox()
  const result = runBootstrap({failingMirror: 'https'})
  assert.equal(result.status, 0, result.stdout)
  const seenByInstaller = result.stdout.trim().split('\n').slice(-4).join('\n')
  assert.match(seenByInstaller, /^BOOTSTRAP NOT_UPDATED /m)
  assert.match(seenByInstaller, /^BOOTSTRAP DONE 3\.25\.0$/m)
  assert.match(repositories(), /^https:\/\/dl-cdn\.alpinelinux\.org\/alpine\/v3\.25\/main$/m)
})

test('a repair with a mirror does not say that the packages were kept', () => {
  shipToInstalledBox()
  const result = runBootstrap()
  assert.equal(result.status, 0, result.stdout)
  assert.doesNotMatch(result.stdout, /NOT_UPDATED/)
})

test('a repair with no mirror stops when a package is missing', () => {
  shipToInstalledBox()
  const result = runBootstrap({failingMirror: 'https', missing: true})
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /STOP no Alpine mirror worked over HTTPS/)
  assert.doesNotMatch(result.stdout, /NOT_UPDATED|DONE/)
})

test('a repair with no mirror stops when a package file is damaged or gone', () => {
  for (const audit of ['U usr/bin/tvheadend', 'X usr/bin/tvheadend']) {
    fs.rmSync(path.join(sandbox, 'root'), {recursive: true, force: true})
    shipToInstalledBox()
    const result = runBootstrap({failingMirror: 'https', audit})
    assert.notEqual(result.status, 0)
    assert.match(result.stdout, /STOP damaged file on the box: \/usr\/bin\/tvheadend$/m)
  }
})

test('a repair stops when a mirror answers but its packages do not install', () => {
  shipToInstalledBox()
  const result = runBootstrap({failingCommand: 'upgrade'})
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /STOP the Alpine packages did not install: ERROR: broken package/)
  assert.doesNotMatch(result.stdout, /NOT_UPDATED/)
})

test('a repair with a mirror downloads a damaged package again', () => {
  shipToInstalledBox()
  const result = runBootstrap({audit: 'tvheadend-4.3_git20260214-r2\nlibjpeg-turbo-3.1-r0'})
  assert.equal(result.status, 0, result.stdout)
  assert.ok(apkCalls().some((call) => call.endsWith(' fix tvheadend libjpeg-turbo')))
})

test('the bootstrap stops when the certificate bundle is missing', () => {
  shipPackages()
  fs.rmSync(path.join(sandbox, 'shipped/ca-certificates-bundle.apk'))
  const result = runBootstrap()
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /STOP ca-certificates-bundle\.apk missing/)
})

test('the bootstrap command passes the computer clock to the box', () => {
  const command = bootstrapCommand({timezone: 'Australia/Sydney',
    now: new Date('2026-12-19T05:06:07.890Z')})
  assert.match(command, /COMPUTER_EPOCH=1797656767 /)
  assert.match(command, /COMPUTER_UTC='2026-12-19 05:06:07' /)
  assert.match(command, /COMPUTER_STAMP=121905062026\.07 /)
  assert.match(command, /^TIMEZONE='Australia\/Sydney' /)
})

test('a box clock within a day of the computer clock stays as it is', () => {
  shipPackages()
  const result = runBootstrap({clock: {box: COMPUTER_EPOCH - 3600, form: 'text'}})
  assert.equal(result.status, 0, result.stdout)
  assert.doesNotMatch(result.stdout, /CLOCK/)
  assert.equal(boxClock(), COMPUTER_EPOCH - 3600)
})

test('an unset box clock is set from the computer before any download', () => {
  shipPackages()
  const result = runBootstrap({clock: {box: 0, form: 'text'}})
  assert.equal(result.status, 0, result.stdout)
  assert.match(result.stdout, /CLOCK set from the computer: 2026-12-19 05:06:07 UTC/)
  assert.equal(boxClock(), COMPUTER_EPOCH)
})

test('a box clock far ahead is set back from the computer', () => {
  shipPackages()
  const result = runBootstrap({clock: {box: COMPUTER_EPOCH + 90 * 86400, form: 'text'}})
  assert.equal(result.status, 0, result.stdout)
  assert.equal(boxClock(), COMPUTER_EPOCH)
})

test('a date command without the text form is set with the numeric form', () => {
  shipPackages()
  const result = runBootstrap({clock: {box: 0, form: 'stamp'}})
  assert.equal(result.status, 0, result.stdout)
  assert.equal(boxClock(), COMPUTER_EPOCH)
})

test('a box clock that cannot be set stops the bootstrap with a clock message', () => {
  shipPackages()
  const result = runBootstrap({clock: {box: 0, form: 'none'}})
  assert.notEqual(result.status, 0)
  assert.match(result.stdout, /STOP the box clock is wrong/)
  assert.equal(fs.existsSync(path.join(sandbox, 'apk-calls')), false)
})
