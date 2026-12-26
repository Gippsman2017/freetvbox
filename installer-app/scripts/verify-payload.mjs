import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {embeddedKeys, verifySums} from '../../tools/installer-signing.mjs'

const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..')
const PAYLOAD_NAME = 'freetvbox-installer-payload.js'

const main = async () => {
  const [folder] = process.argv.slice(2)
  if (!folder) throw new Error('Use: verify-payload.mjs <folder with the payload, sums and .sig>')
  const sums = await fs.readFile(path.join(folder, 'freetvbox-installer-SHA256SUMS.txt'))
  const signature = await fs.readFile(path.join(folder, 'freetvbox-installer-SHA256SUMS.txt.sig'))
  if (!verifySums({sums, signature, publicKey: await installerPublicKey()})) {
    throw new Error('The checksum signature does not match the key in install.sh.')
  }
  const expected = sumFor({sums: sums.toString(), name: PAYLOAD_NAME})
  const actual = crypto.createHash('sha256')
    .update(await fs.readFile(path.join(folder, PAYLOAD_NAME))).digest('hex')
  if (expected !== actual) throw new Error(`${PAYLOAD_NAME} does not match the signed checksum.`)
  console.log(`${PAYLOAD_NAME} matches the signed checksum.`)
}

const installerPublicKey = async () => {
  const shellScript = await fs.readFile(path.join(repoRoot, 'install.sh'), 'utf8')
  const powerShellScript = await fs.readFile(path.join(repoRoot, 'install.ps1'), 'utf8')
  const {spki} = embeddedKeys({shellScript, powerShellScript})
  return crypto.createPublicKey({key: Buffer.from(spki, 'base64'), format: 'der', type: 'spki'})
}

const sumFor = ({sums, name}) => {
  const line = sums.split('\n').find((entry) => entry.trim().endsWith(` ${name}`) ||
    entry.trim().endsWith(`*${name}`))
  if (!line) throw new Error(`The checksums list no ${name}.`)
  return line.split(/\s+/)[0]
}

await main()
