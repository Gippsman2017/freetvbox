export const friendlyTime = (date, timeZone) => {
  const parts = Object.fromEntries(new Intl.DateTimeFormat('en-AU', {timeZone, day: 'numeric',
    month: 'long', year: 'numeric', hour: 'numeric', minute: '2-digit', hourCycle: 'h12'})
    .formatToParts(date).map(({type, value}) => [type, value]))
  const half = /^a/i.test(parts.dayPeriod) ? 'am' : 'pm'
  return `${parts.day} ${parts.month} ${parts.year}, ${Number(parts.hour)}:${parts.minute} ${half}`
}

export const FRIENDLY_TIME = /\d{1,2} [A-Z][a-z]+ \d{4}, \d{1,2}:\d{2} [ap]m/g
