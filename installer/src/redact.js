export const redactSecrets = (value) => {
  if (typeof value === 'string') return redactText(value)
  if (Array.isArray(value)) return value.map(redactSecrets)
  if (value && typeof value === 'object') {
    return Object.fromEntries(Object.entries(value).map(([key, entry]) => [key, redactSecrets(entry)]))
  }
  return value
}

const MASK = '********'

const redactText = (text) => text
  .replace(/\b(psk|passwd|password|pass|key)=\S*/gi, `$1=${MASK}`)
  .replace(/\b(set_pmk|wsec_key|passphrase)\s+("[^"]*"|'[^']*'|\S+)/gi, `$1 ${MASK}`)
