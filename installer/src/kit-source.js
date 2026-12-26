import crypto from 'node:crypto'

export const DEFAULT_UPDATE_SOURCE = 'https://github.com/furey/freetvbox/releases'

const DATA_DIR = '/tmp/sda1/freetvbox'
export const UPDATE_SOURCE_FILE = `${DATA_DIR}/update.source`
const SPKI_ED25519_PREFIX = Buffer.from('302a300506032b6570032100', 'hex')
const FETCH_TIMEOUT_MS = 20000

export const chooseSource = async ({shell, source, env = process.env}) => {
  const chosen = source || env.FREETVBOX_RELEASES || await boxSource(shell)
  return (safeUrl(chosen) ? chosen : DEFAULT_UPDATE_SOURCE).replace(/\/+$/, '')
}

export const saveUpdateSource = ({shell, source}) =>
  shell.upload({data: Buffer.from(`${source}\n`), path: UPDATE_SOURCE_FILE, mode: '644'})

export const signedBy = ({text, signatureHex, updateKeyHex}) => {
  const key = crypto.createPublicKey({key: Buffer.concat([SPKI_ED25519_PREFIX,
    Buffer.from(updateKeyHex.trim(), 'hex')]), format: 'der', type: 'spki'})
  return crypto.verify(null, Buffer.from(text), key, Buffer.from(signatureHex.trim(), 'hex'))
}

export const fetchText = async ({url, fetchImpl}) => {
  const response = await fetchImpl(url, {signal: AbortSignal.timeout(FETCH_TIMEOUT_MS)})
  if (!response.ok) throw new Error(`${url}: ${response.status}`)
  return response.text()
}

const boxSource = async (shell) => {
  const {output} = await shell.run(`cat ${UPDATE_SOURCE_FILE} 2>/dev/null`)
  return output.trim().split('\n')[0]
}

const safeUrl = (text) => /^https?:\/\/[A-Za-z0-9:/._~-]+$/.test(text || '')
