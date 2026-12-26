export const REGIONS = {
  au: {
    name: 'Australia (DVB-T, 7 MHz)',
    plan: () => [
      ...[177.5, 184.5, 191.5, 198.5, 205.625, 212.5, 219.5, 226.5].map((mhz) => channel(mhz, 7)),
      ...range(28, 51).map((number) => channel(529.5 + 7 * (number - 28), 7)),
    ],
  },
  eu: {
    name: 'Europe (DVB-T, 7/8 MHz)',
    plan: () => [
      ...range(5, 12).map((number) => channel(177.5 + 7 * (number - 5), 7)),
      ...range(21, 60).map((number) => channel(474 + 8 * (number - 21), 8)),
    ],
  },
}

export const frequencyPlan = (region = regionForTimeZone()) => {
  const entry = REGIONS[region]
  if (!entry) {
    throw Object.assign(new Error(`No channel plan for region "${region}".`), {
      advice: `Run again with --region ${Object.keys(REGIONS).join(' or ')}.`})
  }
  return entry.plan()
}

export const regionForTimeZone = (zone = Intl.DateTimeFormat().resolvedOptions().timeZone) =>
  zone?.startsWith('Australia/') ? 'au' : zone?.startsWith('Europe/') ? 'eu' : 'unknown'

const channel = (mhz, bandwidth) => ({frequency: Math.round(mhz * 1e6), bandwidth})

const range = (from, to) => Array.from({length: to - from + 1}, (_, i) => from + i)
