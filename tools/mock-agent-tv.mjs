const WIDTH = 64
const HEIGHT = 64
const HEADER = 54
const COUNTDOWN_SECONDS = 60

const FOLDERS = {
  '': [
    {name: 'Films', path: 'Films', kind: 'folder', bytes: 0, children: 60},
    {name: 'Holiday', path: 'Holiday%20%26%20beach.mkv', kind: 'video', bytes: 4.2e9,
      progress: {position_seconds: 1260, length_seconds: 5400, finished: false, refusal: ''}},
    {name: 'Old clip', path: 'old.avi', kind: 'video', bytes: 7e8,
      progress: {position_seconds: 0, length_seconds: 0, finished: false, refusal: 'video_codec'}},
    {name: 'Beach', path: 'beach.jpg', kind: 'photo', bytes: 2e6},
  ],
  Films: Array.from({length: 60}, (_, index) => ({name: `Film ${index + 1}`,
    path: `Films/film-${index + 1}.mkv`, kind: 'video', bytes: 1e9})),
}

export const createAgentTv = ({readBody, sendStatus, control, titleOf, hasAgent}) => {
  const tv = {screen: 'live_tv', kids_menu: false, kids_unlocked: false, game_open: false, in_use: true, playing: null,
    pressed_seconds_ago: 12, states: [], sleep_timer_minutes_left: 0}

  const kidsLocked = () => tv.kids_menu && !tv.kids_unlocked

  const refuse = (response, status, code, extra = {}) =>
    sendStatus(response, status, {error: `Words for ${code}`, code, ...extra})

  const state = () => ({power: control.standby ? 'standby' : 'on', screen: tv.screen,
    kids_menu: tv.kids_menu, kids_menu_locked: kidsLocked(), game_open: tv.game_open,
    sleep_timer_minutes_left: tv.sleep_timer_minutes_left,
    pressed_seconds_ago: tv.pressed_seconds_ago, playing: tv.playing})

  const play = (response, {channel, recording, media, game}) => {
    if (kidsLocked()) return refuse(response, 403, 'kids_menu_open')
    if (tv.game_open && game) return refuse(response, 409, 'game_open')
    if (channel?.startsWith('stream-') && !channel.endsWith('a0')) {
      return refuse(response, 404, 'no_channel')
    }
    if (recording && !titleOf(recording)) return refuse(response, 404, 'no_recording')
    if (media?.path === 'old.avi') {
      return refuse(response, 409, 'cannot_play', {refusal: 'video_codec'})
    }
    if (media && media.place !== 'usb-1') return refuse(response, 404, 'place_gone')
    const woke = control.standby
    tv.kids_menu = false
    const replaced = tv.playing?.title ?? ''
    control.standby = false
    tv.game_open = Boolean(game)
    const kind = recording ? 'recording' : media ? 'media'
      : channel?.startsWith('stream-') ? 'stream' : 'channel'
    tv.playing = game ? null : {kind, state: 'playing', paused: false,
      title: titleOf(channel ?? recording) ?? media?.path ?? 'Harbour FM',
      ...(channel && {channel}), ...(recording && {recording_id: recording}),
      position_seconds: 90, length_seconds: 1800}
    return sendStatus(response, 200, {woke, replaced, playing: tv.playing})
  }

  const playback = (response, {do: wanted}) => {
    if (kidsLocked()) return refuse(response, 403, 'kids_menu_open')
    if (!tv.playing) return refuse(response, 409, 'nothing_plays')
    if (tv.playing.kind === 'stream' && wanted === 'pause') {
      return refuse(response, 409, 'cannot_pause')
    }
    if (wanted === 'stop') tv.playing = null
    if (wanted === 'pause') Object.assign(tv.playing, {paused: true, state: 'paused'})
    if (wanted === 'play') Object.assign(tv.playing, {paused: false, state: 'playing'})
    return sendStatus(response, 200, {playing: tv.playing})
  }

  const standby = (response) => {
    if (!tv.in_use) control.standby = true
    return sendStatus(response, 200, {in_seconds: tv.in_use ? COUNTDOWN_SECONDS : 0})
  }

  const refusalOfScreen = () => {
    if (kidsLocked()) return [403, 'kids_menu_open']
    if (tv.kids_menu) return [403, 'kids_menu_showing']
    if (control.standby) return [409, 'box_in_standby']
    return tv.screen === 'private' ? [409, 'private_screen'] : null
  }

  const picture = (response) => {
    const refusal = refusalOfScreen()
    if (refusal) return refuse(response, ...refusal)
    const bmp = Buffer.alloc(HEADER + WIDTH * HEIGHT * 4, 0x40)
    bmp.fill(0, 0, HEADER)
    bmp.write('BM')
    bmp.writeInt32LE(WIDTH, 18)
    bmp.writeInt32LE(-HEIGHT, 22)
    bmp.writeUInt16LE(32, 28)
    response.writeHead(200, {'Content-Type': 'image/bmp'})
    response.end(bmp)
  }

  const listFolder = (response, {place, path = '', offset = 0, limit = 200}) => {
    if (place !== 'usb-1') return sendStatus(response, 404, {error: 'gone'})
    const entries = FOLDERS[path]
    if (!entries) return sendStatus(response, 404, {error: 'not_found'})
    return sendStatus(response, 200, {count: entries.length, more: false, has_games: false,
      entries: entries.slice(offset, offset + limit)})
  }

  const places = {ready: true, searching: false, places: [
    {id: 'usb-1', kind: 'usb', name: 'HOLIDAY', readable: true, bytes: 6.4e10, format: 'exfat'},
    {id: 'home-1', kind: 'home', name: 'Office computer', readable: true}]}

  return async (request, response, url) => {
    const route = `${request.method} ${url.pathname}`
    const agent = request.headers['x-freetvbox-agent']
    if (url.pathname.startsWith('/agent/')) {
      control.agentCalls.push({path: url.pathname, agent})
      if (agent !== undefined && !hasAgent(agent)) return refuse(response, 401, 'wrong_key')
    }
    const body = request.method === 'POST' ? JSON.parse(await readBody(request) || '{}') : {}
    if (route === 'POST /mock/agent/tv') {
      if ('standby' in body) control.standby = body.standby
      return sendStatus(response, 200, Object.assign(tv, body))
    }
    if (request.method === 'POST') control.calls.push({path: url.pathname, body})
    if (route === 'GET /agent/recording-states') return sendStatus(response, 200, tv)
    if (route === 'GET /agent/state') return sendStatus(response, 200, state())
    if (route === 'GET /agent/screen.bmp') return picture(response)
    if (route === 'POST /agent/play') return play(response, body)
    if (route === 'POST /agent/playback') return playback(response, body)
    if (route === 'POST /agent/standby') return standby(response)
    if (route === 'POST /agent/message') {
      const refusal = refusalOfScreen()
      return refusal ? refuse(response, ...refusal) : sendStatus(response, 200, {shown: true})
    }
    if (route === 'POST /agent/key') {
      if (tv.kids_menu) return refuse(response, ...refusalOfScreen())
      const pressable = ['live_tv', 'guide', 'radio'].includes(tv.screen)
      if (!pressable) return refuse(response, 409, 'key_refused')
      return sendStatus(response, 200, {pressed: body.key})
    }
    if (route === 'GET /media/places') return sendStatus(response, 200, places)
    if (route === 'POST /media/list') return listFolder(response, body)
    return sendStatus(response, 404, {error: 'Unknown route', code: 'bad_input'})
  }
}
