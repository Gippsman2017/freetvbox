export const HOLD_MUSIC_SRC = 'audio/local-forecast-elevator.mp3'
export const HOLD_MUSIC_MUTED_KEY = 'freetvbox.installer.holdMusicMuted'
export const HOLD_MUSIC_VOLUME = 0.3
export const FADE_IN_MS = 2000
export const FADE_OUT_MS = 3000
export const HOLD_MUSIC_CREDIT =
  'Music: “Local Forecast – Elevator” by Kevin MacLeod (incompetech.com), ' +
  'licensed under CC BY 4.0.'
const FADE_TICK_MS = 50

export const fadeVolume = ({from, to, elapsedMs, durationMs}) => {
  if (durationMs <= 0 || elapsedMs >= durationMs) return to
  return from + (to - from) * (Math.max(0, elapsedMs) / durationMs)
}

export const holdMusicToggleLabel = (audible) => audible ? 'Mute the music' : 'Play the music'

export const loadHoldMusicMuted = (storage) => {
  try {
    return storage.getItem(HOLD_MUSIC_MUTED_KEY) === '1'
  } catch {
    return false
  }
}

export const saveHoldMusicMuted = (storage, muted) => {
  try {
    storage.setItem(HOLD_MUSIC_MUTED_KEY, muted ? '1' : '0')
  } catch {
    return
  }
}

export const createHoldMusic = ({makeAudio, onAudibleChange, schedule = setInterval,
  cancel = clearInterval, now = Date.now}) => {
  const state = {audio: null, fadeTimer: null, wanted: false}

  const fadeTo = ({to, durationMs, done}) => {
    cancel(state.fadeTimer)
    const from = state.audio.volume
    const startedAt = now()
    state.fadeTimer = schedule(() => {
      const elapsedMs = now() - startedAt
      state.audio.volume = fadeVolume({from, to, elapsedMs, durationMs})
      if (elapsedMs < durationMs) return
      cancel(state.fadeTimer)
      done?.()
    }, FADE_TICK_MS)
  }

  const silence = () => {
    cancel(state.fadeTimer)
    state.audio.volume = 0
    state.audio.pause()
  }

  const play = async () => {
    state.audio ??= makeAudio()
    state.audio.loop = true
    if (state.audio.paused) state.audio.volume = 0
    try {
      await state.audio.play()
    } catch {
      state.wanted = false
      onAudibleChange(false)
      return false
    }
    return true
  }

  const start = async () => {
    state.wanted = true
    if (!await play()) return false
    if (!state.wanted) {
      silence()
      return false
    }
    onAudibleChange(true)
    fadeTo({to: HOLD_MUSIC_VOLUME, durationMs: FADE_IN_MS})
    return true
  }

  const stop = () => {
    state.wanted = false
    if (!state.audio || state.audio.paused) return
    onAudibleChange(false)
    fadeTo({to: 0, durationMs: FADE_OUT_MS, done: () => state.audio.pause()})
  }

  return {start, stop}
}
