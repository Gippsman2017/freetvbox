export const REPORT_LIMIT = 60000

export const reportText = ({report, limit = REPORT_LIMIT}) => {
  const room = limit - inCodeBlock('').length
  const texts = LINE_LIMITS.map((lines) => JSON.stringify(shortened({value: report, lines}), null, 2))
  return texts.find((text) => text.length <= room) ?? texts.at(-1).slice(0, room)
}

export const inCodeBlock = (text) => `\`\`\`json\n${text}\n\`\`\`\n`

const LINE_LIMITS = [Infinity, 100, 70, 50, 35, 25, 15, 8]

const shortened = ({value, lines}) => {
  if (typeof value === 'string') return withoutMiddle({all: value.split('\n'), lines}).join('\n')
  if (Array.isArray(value)) {
    return value.every((entry) => typeof entry === 'string') ? withoutMiddle({all: value, lines}) : value
  }
  if (!value || typeof value !== 'object') return value
  return Object.fromEntries(Object.entries(value)
    .map(([name, entry]) => [name, shortened({value: entry, lines})]))
}

const withoutMiddle = ({all, lines}) => {
  if (all.length <= lines) return all
  const first = Math.floor(lines / 3)
  const last = lines - first
  return [...all.slice(0, first), `… ${all.length - lines} lines were cut here …`, ...all.slice(-last)]
}
