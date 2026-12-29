export const WINDOW_MS = 14000

export const REMOTES = [
  { id: 'numbers', title: 'Number keys', order: 'Up, Down, Left, Right, 6, 9, 1, 5, Red' },
  {
    id: 'button-123',
    title: '123 button',
    order: 'Up, Down, Left, Right, 123 with your hand cupped over the top end of the remote, '
      + '6, 9, 1, 5 with your hand away, 123 with your hand over the top end again, then Red with '
      + 'your hand away'
  }
]

export const PRINTED_ORDER = 'Within 14 seconds, press Up, Down, Left, Right, 6, 9, 1, 5, then Red, and if '
  + 'your remote has a 123 button, also press 123 before 6 and before Red, with your hand cupped over '
  + 'the top end of the remote.'

export const timelineFor = (view) => {
  const steps = STEPS.filter(({ cover }) => !cover || view !== 'numbers')
  let start = 0
  const timed = steps.map((step) => {
    const from = start
    start += step.ms
    return { ...step, from, to: start, pressFrom: from + (step.cover ? COVER_PRESS_MS : 0) }
  })
  const red = timed.find(({ key }) => key === 'red')
  return { view, steps: timed, loopMs: start, lastPressMs: red.pressFrom }
}

export const stateAt = ({ timeline, elapsed }) => {
  const { steps, view, lastPressMs } = timeline
  const step = steps.find(({ to }) => elapsed < to) ?? steps.at(-1)
  const press = step.key ? pressDepth(elapsed - step.pressFrom) : 0
  const isShown = (id) => view === 'both' || view === id
  const remoteState = (id) => ({
    key: isShown(id) && press && !(step.cover && id === 'numbers') ? step.key : null,
    press,
    waves: isShown(id) && step.key && !step.cover ? signalWaves(elapsed - step.pressFrom) : NO_WAVES,
    isRingLit: Boolean(step.arrow),
    isWaiting: Boolean(step.cover) && id === 'numbers',
    hand: id === 'button-123' ? handPlace({ steps, elapsed }) : null,
    hasNumbers: id === 'button-123' && isNumberMode({ steps, elapsed })
  })
  return {
    caption: captionFor({ step, view }),
    windowShare: Math.min(elapsed, lastPressMs + PRESS_MS) / WINDOW_MS,
    remotes: Object.fromEntries(REMOTES.map(({ id }) => [id, remoteState(id)]))
  }
}

export const stillFor = (view) => ({
  caption: {
    title: 'Up, Down, Left, Right, 6, 9, 1, 5, Red',
    note: STILL_NOTES[view]
  },
  windowShare: 0,
  remotes: Object.fromEntries(REMOTES.map(({ id }) => [id, {
    key: null, press: 0, isRingLit: true, waves: NO_WAVES, hand: null, hasNumbers: true, isStill: true
  }]))
})

const KEY_GAP_MS = 800
const PRESS_MS = 520
const COVER_MS = 2500
const COVER_PRESS_MS = 1300
const PRESS_RAMP_MS = 70
const WAVE_GAP_MS = 80
const WAVE_MS = 360
const NO_WAVES = [false, false, false]
const HAND_MOVES = {
  slideIn: [0, 850], lower: [600, 1200], lift: [1800, 2120], slideOut: [1960, 2600]
}

const ON_THE_RING = 'On the ring around OK'
const SIGNAL_END = 'That end is where its signal comes out'
const SOON = 'Straight away, within about 4 seconds'
const NUMBER_NOTES = { both: SOON, 'button-123': SOON, numbers: 'On the number keys' }

const arrowStep = (key, title) => ({ key, title, note: ON_THE_RING, arrow: true, ms: KEY_GAP_MS })
const numberStep = (key) => ({ key, title: key, note: NUMBER_NOTES, ms: KEY_GAP_MS })
const coverStep = (nextKey) => ({
  key: '123',
  title: 'Cup the top end, press 123',
  note: { both: `Number keys: skip this and go straight to ${nextKey}`, 'button-123': SIGNAL_END },
  cover: true,
  ms: COVER_MS
})

const STEPS = [
  { title: 'Wait for “Welcome to Fetch”', note: 'The 14 seconds start here', arrow: true, ms: 1000 },
  arrowStep('up', 'Up'),
  arrowStep('down', 'Down'),
  arrowStep('left', 'Left'),
  arrowStep('right', 'Right'),
  coverStep('6'),
  ...['6', '9', '1', '5'].map(numberStep),
  coverStep('Red'),
  { key: 'red', title: 'Red', note: 'The key with the red dot', ms: 1000 },
  { title: 'The box restarts by itself', note: 'It takes a few seconds', ms: 3500 }
]

const STILL_NOTES = {
  both: 'With a 123 button, cup the top end and press 123 before 6 and before Red',
  'button-123': 'Cup the top end and press 123 before 6 and before Red',
  numbers: 'Up, Down, Left and Right are on the ring around OK'
}

const captionFor = ({ step, view }) => ({
  title: step.title,
  note: typeof step.note === 'string' ? step.note : step.note[view]
})

const isNumberMode = ({ steps, elapsed }) => {
  const [on, off] = steps.filter(({ cover }) => cover)
  return Boolean(on) && elapsed >= on.pressFrom && elapsed < off.pressFrom
}

const pressDepth = (since) => {
  if (since < 0 || since >= PRESS_MS) return 0
  return Math.max(0.01, Math.min(1, since / PRESS_RAMP_MS, (PRESS_MS - since) / PRESS_RAMP_MS))
}

const signalWaves = (since) => NO_WAVES.map((_, index) =>
  since >= index * WAVE_GAP_MS && since < index * WAVE_GAP_MS + WAVE_MS)

const handPlace = ({ steps, elapsed }) => {
  const cover = steps.findLast((step) => step.cover && elapsed >= step.from)
  const since = cover ? elapsed - cover.from : Infinity
  const { slideIn, lower, lift, slideOut } = HAND_MOVES
  if (since >= slideOut[1]) return null
  return {
    away: 1 - eased(since, slideIn) + eased(since, slideOut),
    lifted: 1 - eased(since, lower) + eased(since, lift)
  }
}

const eased = (since, [from, to]) => {
  const share = Math.max(0, Math.min(1, (since - from) / (to - from)))
  return share < 0.5 ? 4 * share ** 3 : 1 - (2 - 2 * share) ** 3 / 2
}
