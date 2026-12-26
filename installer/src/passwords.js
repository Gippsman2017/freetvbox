import crypto from 'node:crypto'

export const randomPassword = (length = 20) => {
  const alphabet = 'abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789'
  return [...crypto.randomBytes(length)].map((byte) => alphabet[byte % alphabet.length]).join('')
}

export const sha512Crypt = ({password, salt = randomSalt(), rounds = DEFAULT_ROUNDS}) => {
  const key = Buffer.from(password, 'utf8')
  const saltBytes = Buffer.from(salt.slice(0, 16), 'utf8')
  const digestB = sha512(key, saltBytes, key)
  const digestA = sha512(key, saltBytes, repeatTo(digestB, key.length), ...bitBlocks({key, digestB}))
  const bytesP = repeatTo(sha512(...Array(key.length).fill(key)), key.length)
  const bytesS = repeatTo(sha512(...Array(16 + digestA[0]).fill(saltBytes)), saltBytes.length)
  let current = digestA
  for (let round = 0; round < rounds; round++) {
    const parts = [round % 2 ? bytesP : current]
    if (round % 3) parts.push(bytesS)
    if (round % 7) parts.push(bytesP)
    parts.push(round % 2 ? current : bytesP)
    current = sha512(...parts)
  }
  const roundsPart = rounds === DEFAULT_ROUNDS ? '' : `rounds=${rounds}$`
  return `$6$${roundsPart}${saltBytes.toString('utf8')}$${encodeDigest(current)}`
}

const DEFAULT_ROUNDS = 5000
const ALPHABET = './0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz'
const BYTE_ORDER = [
  [0, 21, 42], [22, 43, 1], [44, 2, 23], [3, 24, 45], [25, 46, 4], [47, 5, 26], [6, 27, 48],
  [28, 49, 7], [50, 8, 29], [9, 30, 51], [31, 52, 10], [53, 11, 32], [12, 33, 54], [34, 55, 13],
  [56, 14, 35], [15, 36, 57], [37, 58, 16], [59, 17, 38], [18, 39, 60], [40, 61, 19], [62, 20, 41],
]

const sha512 = (...parts) => {
  const hash = crypto.createHash('sha512')
  for (const part of parts) hash.update(part)
  return hash.digest()
}

const bitBlocks = ({key, digestB}) => {
  const blocks = []
  for (let length = key.length; length > 0; length >>= 1) blocks.push(length & 1 ? digestB : key)
  return blocks
}

const repeatTo = (bytes, length) => {
  const out = Buffer.alloc(length)
  for (let at = 0; at < length; at += bytes.length) bytes.copy(out, at, 0, Math.min(bytes.length, length - at))
  return out
}

const encodeDigest = (digest) => {
  const groups = BYTE_ORDER.map(([a, b, c]) => encode24({high: digest[a], mid: digest[b], low: digest[c],
    chars: 4}))
  return groups.join('') + encode24({high: 0, mid: 0, low: digest[63], chars: 2})
}

const encode24 = ({high, mid, low, chars}) => {
  let value = (high << 16) | (mid << 8) | low
  let out = ''
  for (let i = 0; i < chars; i++) {
    out += ALPHABET[value & 0x3f]
    value >>= 6
  }
  return out
}

const randomSalt = () => [...crypto.randomBytes(16)].map((byte) => ALPHABET[byte & 0x3f]).join('')
