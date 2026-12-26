#!/usr/bin/env node
import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const SHELL_KEY_LINE = /^INSTALLER_KEY='[^']*'$/m
const POWERSHELL_MODULUS_LINE = /^(\s*)\$InstallerKeyModulus = '[^']*'$/m
const POWERSHELL_EXPONENT_LINE = /^(\s*)\$InstallerKeyExponent = '[^']*'$/m
const KEY_BITS = 3072
const USAGE = `installer-signing.mjs: sign the installer checksums

Usage:
  FREETVBOX_INSTALLER_SIGNING_KEY=<path> node tools/installer-signing.mjs keygen
  FREETVBOX_INSTALLER_SIGNING_KEY=<path> node tools/installer-signing.mjs sign <sums-file>

keygen writes a new RSA-${KEY_BITS} private key to FREETVBOX_INSTALLER_SIGNING_KEY (never inside
the repo) and puts the public key into install.sh and install.ps1. sign checks that the key
matches both scripts, then writes <sums-file>.sig: an RSA PKCS#1 v1.5 SHA-256 signature that
macOS openssl (LibreSSL) and Windows PowerShell 5.1 both verify.`

export const signSums = ({sums, privateKeyPem}) =>
  crypto.sign('sha256', Buffer.from(sums), crypto.createPrivateKey(privateKeyPem))

export const verifySums = ({sums, signature, publicKey}) =>
  crypto.verify('sha256', Buffer.from(sums), publicKey, signature)

export const stampInstallerKey = ({shellScript, powerShellScript, publicKey}) => {
  const {spki, modulus, exponent} = keyForms(publicKey)
  return {
    shellScript: shellScript.replace(SHELL_KEY_LINE, `INSTALLER_KEY='${spki}'`),
    powerShellScript: powerShellScript
      .replace(POWERSHELL_MODULUS_LINE, `$1$InstallerKeyModulus = '${modulus}'`)
      .replace(POWERSHELL_EXPONENT_LINE, `$1$InstallerKeyExponent = '${exponent}'`),
  }
}

export const embeddedKeys = ({shellScript, powerShellScript}) => {
  const spki = shellScript.match(SHELL_KEY_LINE)?.[0].split("'")[1] || ''
  const modulus = powerShellScript.match(POWERSHELL_MODULUS_LINE)?.[0].split("'")[1] || ''
  const exponent = powerShellScript.match(POWERSHELL_EXPONENT_LINE)?.[0].split("'")[1] || ''
  return {spki, modulus, exponent}
}

export const scriptsHoldKey = ({shellScript, powerShellScript, publicKey}) => {
  const expected = keyForms(publicKey)
  const embedded = embeddedKeys({shellScript, powerShellScript})
  return embedded.spki === expected.spki && embedded.modulus === expected.modulus &&
    embedded.exponent === expected.exponent
}

const keyForms = (publicKey) => {
  const key = publicKey instanceof crypto.KeyObject ? publicKey : crypto.createPublicKey(publicKey)
  const {n, e} = key.export({format: 'jwk'})
  return {
    spki: key.export({format: 'der', type: 'spki'}).toString('base64'),
    modulus: Buffer.from(n, 'base64url').toString('base64'),
    exponent: Buffer.from(e, 'base64url').toString('base64'),
  }
}

const keygen = async () => {
  const keyFile = signingKeyFile()
  if (await exists(keyFile)) throw new Error(`${keyFile} already exists; not replacing it.`)
  const {privateKey, publicKey} = crypto.generateKeyPairSync('rsa', {modulusLength: KEY_BITS})
  await fs.mkdir(path.dirname(keyFile), {recursive: true})
  await fs.writeFile(keyFile, privateKey.export({format: 'pem', type: 'pkcs8'}),
    {mode: 0o600, flag: 'wx'})
  const scripts = await readScripts()
  const stamped = stampInstallerKey({...scripts, publicKey})
  await fs.writeFile(scriptPath('install.sh'), stamped.shellScript)
  await fs.writeFile(scriptPath('install.ps1'), stamped.powerShellScript)
  console.log(`Private key: ${keyFile} (keep it safe and backed up; it is not in the repo)`)
  console.log('Public key:  install.sh and install.ps1 (commit both)')
}

const sign = async (sumsFile) => {
  const privateKeyPem = await fs.readFile(signingKeyFile(), 'utf8')
  const publicKey = crypto.createPublicKey(crypto.createPrivateKey(privateKeyPem))
  if (!scriptsHoldKey({...(await readScripts()), publicKey})) {
    throw new Error('The installer signing key does not match the key in install.sh and install.ps1.')
  }
  const sums = await fs.readFile(sumsFile)
  const signature = signSums({sums, privateKeyPem})
  if (!verifySums({sums, signature, publicKey})) throw new Error('The new signature does not verify.')
  await fs.writeFile(`${sumsFile}.sig`, signature)
  console.log(`Signed ${sumsFile}`)
}

const readScripts = async () => ({
  shellScript: await fs.readFile(scriptPath('install.sh'), 'utf8'),
  powerShellScript: await fs.readFile(scriptPath('install.ps1'), 'utf8'),
})

const scriptPath = (name) => path.join(REPO_ROOT, name)

const signingKeyFile = () => {
  const keyFile = process.env.FREETVBOX_INSTALLER_SIGNING_KEY
  if (!keyFile) throw new Error('Set FREETVBOX_INSTALLER_SIGNING_KEY to the private key path.')
  const resolved = path.resolve(keyFile)
  if (resolved.startsWith(`${REPO_ROOT}${path.sep}`)) {
    throw new Error('Keep the signing key outside the repo.')
  }
  return resolved
}

const exists = (file) => fs.access(file).then(() => true, () => false)

const main = async () => {
  const [command, file] = process.argv.slice(2)
  if (command === 'keygen') return keygen()
  if (command === 'sign' && file) return sign(path.resolve(file))
  console.log(USAGE)
  process.exitCode = command ? 2 : 0
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  main().catch((error) => {
    console.error(error.message)
    process.exitCode = 1
  })
}
