import {createHash} from 'node:crypto'
import {execFileSync} from 'node:child_process'
import {existsSync, mkdirSync, readFileSync, writeFileSync, appendFileSync} from 'node:fs'
import {dirname, join} from 'node:path'
import {homedir} from 'node:os'
import {fileURLToPath} from 'node:url'

const REPO = join(dirname(fileURLToPath(import.meta.url)), '..')
const MEDIA = process.env.FREETVBOX_MEDIA ?? join(homedir(), 'code/furey/freetvbox-media')
const RAW = join(MEDIA, 'game-sounds/raw')
const LEDGER = join(MEDIA, 'game-sounds/ledger.jsonl')
const OUT = process.env.FREETVBOX_SOUND_OUT ?? join(REPO, 'ui/art/sounds')
const API = 'https://api.elevenlabs.io/v1'
const RAW_FORMAT = 'mp3_44100_128'
const RATE = 24000
const NAME_BYTES = 24
const ENTRY_BYTES = 32
const HEADER_BYTES = 12
const EDGE_FADE_MS = 5
const VOICE = {model: 'eleven_v4',
  settings: {stability: 0.5, similarity_boost: 0.75, use_speaker_boost: true}, tag: '[excited]',
  before: 'And here it comes, the whole crowd is on its feet...', after: 'The crowd goes wild!'}
const ANNOUNCERS = {
  australian: {prefix: 'v', name: 'Brad', accent: 'Australian', id: 'MeZIM6TY8r8zEtHJpRUs'},
  american: {prefix: 'u', name: 'Brian', accent: 'American', id: 'nPczCjzI2devNBz1zQrb'},
}
const GRUNT = {id: 'cgSgspJ2msm6clMCkdW9', model: 'eleven_v4',
  settings: {stability: 0.5, similarity_boost: 0.75, use_speaker_boost: true}}
const HIT_FLOOR = 0.3
const KILL_MS = 1000
const KILL_FADE_MS = 150
const CLIPPED_ONSET_MS = 20
const SPEECH_ATTEMPTS = 5
const LEVELS = {
  voice: {rms: 0.085, peak: 0.34},
  crowd: {rms: 0.035, peak: 0.16},
  effect: {rms: 0.07, peak: 0.25},
}
const TRIMS = {
  voice: {floor: 0.005, leadMs: 50, tailMs: 220, fadeOutMs: 8},
  crowd: {floor: 0.03, leadMs: 10, tailMs: 100, fadeOutMs: 300},
  effect: {floor: 0.03, leadMs: 2, tailMs: 40, fadeOutMs: 10},
}
const COIN = {prompt: 'bright arcade coin pickup chime, single short sparkle', seconds: 0.5}
const COURT_BOUNCE_SHAPE = 'highpass=f=50,equalizer=f=180:t=q:w=1:g=3,' +
  'equalizer=f=1300:t=q:w=1.2:g=-3'

const main = async ([mode = 'build', only]) => {
  if (mode === 'fetch') return fetchAll(only)
  if (mode === 'samples') return writeSampleWavs()
  if (mode === 'voice-sampler') return writeVoiceSampler()
  return buildBanks()
}

const say = (line, texts) => ({line, kind: 'voice', texts})

const crowd = (name, prompt, seconds, takes = 2) =>
  ({name: `c-${name}`, kind: 'crowd', prompt, seconds, takes})

const effect = (name, prompt, seconds, shape) =>
  ({name, kind: 'effect', prompt, seconds, takes: 1, shape})

const withGrunt = (clip, {text, tag, atMs, level}) => ({...clip, grunt: {text, tag, atMs, level}})

export const GAMES = {
  golf: [
    effect('hit', 'mini golf putter gently tapping a golf ball, one soft click, close up', 0.5),
    effect('wall', 'golf ball knocking once off a wooden rail, short dull knock', 0.5),
    effect('drop', 'golf ball dropping into the cup and rattling in the hole', 1),
    effect('splash', 'small ball plopping into a pond, short light splash', 1),
    effect('chip', COIN.prompt, COIN.seconds),
    say('great-shot', ['Great shot!', 'Ooh, great shot!', 'What a great shot!']),
    say('par', ['Par!', "That's par!", 'Par! Nice!']),
    say('birdie', ['Birdie!', 'Birdie! Yes!', 'A birdie!']),
    say('hole-in-one', ['Hole in one!!', 'Hole in one! Wow!', 'Wow, hole in one!']),
    crowd('clap', 'polite golf gallery clapping softly, small crowd, short', 2),
    crowd('applause', 'golf gallery applause and cheering after a great putt', 2.5),
    crowd('ooh', 'small golf crowd going ooh in disappointment', 1.5),
  ],
  tennis: [
    effect('hit', 'tennis racket hitting a tennis ball, one crisp pock', 0.5),
    effect('smash', 'powerful tennis smash, racket whacks the ball hard with a whoosh', 0.7),
    effect('wall', 'tennis ball bounce on a hard court, single bounce, heavy and punchy', 0.5,
      COURT_BOUNCE_SHAPE),
    say('out', ["That's out!", 'Out!', "Ball's out!"]),
    say('game', ['Game!', "That's game!", 'Game! Well played!']),
    say('match-point', ['Match point!', "It's match point!", 'Match point!']),
    say('what-a-shot', ['What a shot!', 'Oh, what a shot!', 'Wow, what a shot!']),
    crowd('cheer', 'tennis stadium crowd cheering and clapping after a point', 2),
    crowd('applause', 'big tennis stadium crowd applause and cheering, match won', 3),
  ],
  racer: [
    effect('crash', 'cartoon arcade car crash, short metal crunch and bump', 1),
    effect('eat', COIN.prompt, COIN.seconds),
    say('lets-go', ["Let's go!", "Ready? Let's go!", "Here we go, let's go!"]),
    say('stage-clear', ['Stage clear!', 'Stage clear! Awesome!', 'Stage clear!']),
    effect('shift-up', 'race car gear shift up, one short crisp mechanical clunk, close up', 0.5),
    effect('shift-down', 'race car gear shift down, one short low heavy mechanical clunk', 0.5),
    say('shield', ['Shield!', 'Shield up!', 'Got a shield!']),
    say('extra-life', ['Extra life!', 'Extra life! Nice!', 'An extra life!']),
    crowd('roar', 'race track crowd roaring and cheering as cars cross the line', 2.5),
  ],
  snake: [
    effect('eat', 'cartoon snake chomp, one quick crunchy bite', 0.5),
    effect('bump', 'springy cartoon rubber bumper boing, bouncy and wobbly, a lucky save, ' +
      'no metal', 0.6),
    effect('bumper-get', 'cartoon spring pickup, quick bouncy sproing then a bright sparkle chime',
      0.6),
    effect('snake-life', 'magical arcade extra life pickup, bright rising sparkle chime arpeggio',
      0.8),
    effect('snake-die', 'cartoon character pops apart into pieces with quick soft bubbly pops, ' +
      'then a sad descending wah wah', 1.2),
    effect('respawn', 'soft magical pop as a small cartoon character reappears, short bright ' +
      'bloop with a twinkle', 0.5),
    effect('fence-tick', 'single short electric click, tiny spark snap', 0.5),
    effect('fence-on', 'high voltage fence powers up, deep menacing hum rising into crackling arcs',
      0.9),
    effect('fence-off', 'electric hum powers down with a soft clunk', 0.7),
    withGrunt(effect('zap', 'cartoon electric shock, loud crackling high voltage buzz zzzt with ' +
      'flickering sparks, then a small sooty pop', 1),
    {text: 'Oof!', tag: '[surprised]', atMs: 60, level: 1.1}),
    effect('fire-on', 'a wall of fire ignites, big whoosh of flames then roaring crackle', 0.9),
    effect('fire-off', 'fire put out, short hiss of steam and a dying crackle', 0.7),
    withGrunt(effect('burn', 'cartoon flames flare up in a quick whoosh, then crackling and ' +
      'sizzling as something burns to ash', 1), {text: 'Ooh!', tag: '[startled]', atMs: 0,
      level: 1.1}),
    effect('stone-on', 'heavy stone wall grinds up out of the ground, deep rumble and scraping rock',
      0.9),
    effect('stone-off', 'stone wall sinks into the ground, low rumble and trickling gravel', 0.7),
    withGrunt(effect('crunch', 'heavy cartoon body thud into a stone wall, deep impact, stone ' +
      'grinding, then the stone cracks and crumbles into rubble', 1),
    {text: 'Oomph!', tag: '[grunts]', atMs: 0, level: 1.1}),
    effect('cross', 'quick soft whoosh, very short', 0.5),
    say('watch-fence', ['Watch the fence!', 'Fence coming!', 'Watch out, fence coming!']),
    say('fence-down', ['Fence down!', 'Fence down! Nice!', 'Fence down!']),
    say('challenger', ['Challenger!', 'A challenger!', 'Here comes a challenger!']),
    say('level-up', ['Level up!', 'Level up! Nice!', 'Level up!']),
    crowd('hiss', 'soft snake hiss, short and gentle', 1),
  ],
  bricks: [
    effect('brick', 'arcade brick breaking, short glassy crack and crumble', 0.5),
    effect('hit', 'arcade paddle hitting a ball, soft rubbery bonk', 0.5),
    say('nice', ['Nice!', 'Nice one!', 'Ooh, nice!']),
    say('round-clear', ['Round clear!', 'Round clear! Great job!', 'Round clear!']),
    say('last-ball', ['Last ball!', 'Last ball! You got this!', 'Last ball, you can do it!']),
    crowd('ooh', 'arcade crowd going ooh in sympathy, short', 1.5),
    crowd('cheer', 'small arcade crowd cheering and clapping', 2),
  ],
  runner: [
    effect('chip', COIN.prompt, COIN.seconds),
    say('you-did-it', ['You did it!', 'Yes! You did it!', 'You did it!']),
    say('come-on', ['Come on!', 'Come on, you got this!', 'Come on, keep going!']),
    say('new-best', ['New best!', 'A new best!', 'New best! Amazing!']),
    crowd('cheer', 'small crowd cheering hooray, short', 1.5),
  ],
}

const fetchAll = async (only) => {
  if (!process.env.ELEVENLABS_API_KEY) throw new Error('ELEVENLABS_API_KEY is not set')
  for (const clip of allClips().filter(({name}) => !only || name === only)) {
    if (clip.kind === 'voice') await fetchSpeech(clip)
    else for (const request of requestsFor(clip)) await fetchRaw(request)
    if (clip.grunt) await fetchGrunt(clip.grunt)
  }
}

const fetchGrunt = async (grunt) => {
  const request = gruntRequest(grunt)
  await fetchRaw(request)
  console.log(`  grunt "${grunt.text}" heard as "${await transcribe(rawPath(request))}"`)
}

const gruntRequest = ({text, tag}) => ({type: 'grunt', text, tag, seed: 2000})

const fetchSpeech = async (clip) => {
  for (const [take, text] of clip.texts.entries()) {
    for (const request of speechAttempts(clip.announcer, text, take)) {
      await fetchRaw(request)
      if (speechPasses(request, await transcribe(rawPath(request)), text)) break
      console.log(`  rejected: "${text}" heard as "${cachedTranscript(rawPath(request))}"`)
    }
  }
}

const speechAttempts = (announcer, text, take) => [false, true].flatMap((plain) =>
  Array.from({length: SPEECH_ATTEMPTS}, (_, attempt) => ({type: 'speech', announcer, text,
    seed: 1000 + take + 100 * attempt, ...(plain ? {plain} : {})})))

const acceptedSpeech = (announcer, text, take) => {
  const accepted = speechAttempts(announcer, text, take).find((request) =>
    existsSync(`${rawPath(request)}.stt.json`) &&
    speechPasses(request, cachedTranscript(rawPath(request)), text))
  if (!accepted) {
    throw new Error(`${announcer} "${text}" take ${take + 1}: no take matches its transcript`)
  }
  return accepted
}

const transcribe = async (path) => {
  if (existsSync(`${path}.stt.json`)) return cachedTranscript(path)
  const form = new FormData()
  form.append('model_id', 'scribe_v1')
  form.append('language_code', 'en')
  form.append('file', new Blob([readFileSync(path)]), 'clip.mp3')
  const response = await fetch(`${API}/speech-to-text`, {method: 'POST',
    headers: {'xi-api-key': process.env.ELEVENLABS_API_KEY}, body: form})
  if (!response.ok) throw new Error(`ElevenLabs STT ${response.status}: ${await response.text()}`)
  writeFileSync(`${path}.stt.json`, JSON.stringify(await response.json()))
  return cachedTranscript(path)
}

const cachedTranscript = (path) => JSON.parse(readFileSync(`${path}.stt.json`, 'utf8')).text

const speechPasses = (request, heard, text) =>
  sameWords(heard, text) && !clippedOnset(decodeRaw(request))

const clippedOnset = (samples) => {
  const onset = Math.round(RATE * CLIPPED_ONSET_MS / 1000)
  const loudest = peakOf(samples)
  return samples.slice(0, onset).some((value) => Math.abs(value) > loudest * 0.1)
}

const sameWords = (heard, text) => words(heard) === words(text)

const words = (text) => text.toLowerCase().replace(/\[[^\]]*\]/g, ' ').replace(/[^a-z ]/g, '')
  .split(/\s+/).filter(Boolean).join(' ')

const buildBanks = () => {
  mkdirSync(OUT, {recursive: true})
  for (const [game, clips] of Object.entries(GAMES)) {
    const entries = withAnnouncers(clips).flatMap((clip) => requestsFor(clip).map((request) =>
      ({name: clip.name, samples: finished(clip.kind, clipSamples(clip, request))})))
    const path = join(OUT, `${game}.snd`)
    writeFileSync(path, bank(entries))
    const seconds = entries.reduce((total, {samples}) => total + samples.length, 0) / RATE
    console.log(`${path} ${readFileSync(path).length} bytes ${seconds.toFixed(1)} s`)
  }
}

const writeSampleWavs = () => {
  const folder = join(REPO, 'build/game-sound-samples')
  mkdirSync(folder, {recursive: true})
  for (const [game, clips] of Object.entries(GAMES)) {
    withAnnouncers(clips).forEach((clip) => requestsFor(clip).forEach((request, take) => {
      const samples = adpcmRoundTrip(finished(clip.kind, clipSamples(clip, request)))
      writeFileSync(join(folder, `${game}-${clip.name}-${take + 1}.wav`), wav(samples))
    }))
  }
  console.log(folder)
}

const GAME_TITLES = {golf: 'Mini golf', tennis: 'Tennis', racer: 'Racer', snake: 'Snake',
  bricks: 'Bricks', runner: 'Runner'}

const writeVoiceSampler = () => {
  const folder = join(REPO, 'build/voice-sampler')
  mkdirSync(folder, {recursive: true})
  const lines = Object.entries(GAMES).flatMap(([game, clips]) => withAnnouncers(clips)
    .filter(({kind}) => kind === 'voice')
    .map((clip) => ({
      title: `${GAME_TITLES[game]}: ${clip.texts[0]}`,
      subtitle: `${ANNOUNCERS[clip.announcer].name}, ${ANNOUNCERS[clip.announcer].accent}:  ` +
        clip.texts.join('  /  ').replaceAll("'", '’'),
      clips: requestsFor(clip).map((request) => finished('voice', decodeRaw(request))),
    })))
  const segments = lines.map((segment, index) => {
    const file = `${String(index).padStart(2, '0')}.wav`
    writeFileSync(join(folder, file), wav(spaced(segment.clips.map(adpcmRoundTrip))))
    return {file, card: file.replace('.wav', '.png'), title: segment.title.replaceAll("'", '’'),
      subtitle: segment.subtitle}
  })
  writeFileSync(join(folder, 'segments.json'), `${JSON.stringify(segments, null, 2)}\n`)
  console.log(folder)
}

const withAnnouncers = (clips) => clips.flatMap((clip) => clip.kind !== 'voice' ? [clip] :
  Object.entries(ANNOUNCERS).map(([announcer, {prefix}]) =>
    ({...clip, announcer, name: `${prefix}-${clip.line}`})))

const spaced = (clips) => {
  const silence = (ms) => new Int16Array(Math.round(RATE * ms / 1000))
  const parts = [silence(700), ...clips.flatMap((clip) => [clip, silence(500)]), silence(500)]
  const out = new Int16Array(parts.reduce((total, part) => total + part.length, 0))
  parts.reduce((offset, part) => {
    out.set(part, offset)
    return offset + part.length
  }, 0)
  return out
}

const allClips = () => withAnnouncers(Object.values(GAMES).flat())

const requestsFor = (clip) => {
  if (clip.kind === 'voice') {
    return clip.texts.map((text, take) => acceptedSpeech(clip.announcer, text, take))
  }
  return Array.from({length: clip.takes}, (_, take) =>
    ({type: 'effect', prompt: clip.prompt, seconds: clip.seconds, take}))
}

const requestKey = (request) => {
  if (request.type === 'grunt') return {...request, voice: GRUNT, format: RAW_FORMAT}
  if (request.type !== 'speech') return {...request, format: RAW_FORMAT}
  return {...request, voice: {...VOICE, id: ANNOUNCERS[request.announcer].id}, format: RAW_FORMAT}
}

const rawPath = (request) => {
  const hash = createHash('sha256').update(JSON.stringify(requestKey(request))).digest('hex')
  return join(RAW, `${hash.slice(0, 20)}.mp3`)
}

const fetchRaw = async (request) => {
  const path = rawPath(request)
  if (existsSync(path)) return
  mkdirSync(RAW, {recursive: true})
  const response = await fetch(...apiCall(request))
  if (!response.ok) throw new Error(`ElevenLabs ${response.status}: ${await response.text()}`)
  writeFileSync(path, Buffer.from(await response.arrayBuffer()))
  writeFileSync(`${path}.json`, `${JSON.stringify(requestKey(request), null, 2)}\n`)
  const credits = Number(response.headers.get('character-cost') ?? 0)
  appendFileSync(LEDGER, `${JSON.stringify({file: path.split('/').pop(), ...request,
    credits, at: new Date().toISOString()})}\n`)
  console.log(`${request.text ?? request.prompt} (${credits} credits)`)
}

const apiCall = (request) => {
  const headers = {'xi-api-key': process.env.ELEVENLABS_API_KEY,
    'Content-Type': 'application/json'}
  if (request.type === 'grunt') {
    return [`${API}/text-to-speech/${GRUNT.id}?output_format=${RAW_FORMAT}`, {method: 'POST',
      headers, body: JSON.stringify({text: `${request.tag} ${request.text}`, model_id: GRUNT.model,
        voice_settings: GRUNT.settings, seed: request.seed, apply_text_normalization: 'off'})}]
  }
  if (request.type === 'speech') {
    const voiceId = ANNOUNCERS[request.announcer].id
    return [`${API}/text-to-speech/${voiceId}?output_format=${RAW_FORMAT}`, {method: 'POST',
      headers, body: JSON.stringify({text: `${VOICE.tag} ${request.text}`, model_id: VOICE.model,
        voice_settings: VOICE.settings, seed: request.seed, apply_text_normalization: 'off',
        ...(request.plain ? {} : {previous_text: VOICE.before, next_text: VOICE.after})})}]
  }
  return [`${API}/sound-generation?output_format=${RAW_FORMAT}`, {method: 'POST', headers,
    body: JSON.stringify({text: request.prompt, duration_seconds: request.seconds,
      prompt_influence: 0.6})}]
}

const clipSamples = (clip, request) => {
  const body = decodeRaw(request, clip.shape)
  return clip.grunt ? withGruntLaid(body, clip.grunt) : body
}

const withGruntLaid = (body, grunt) => {
  const sound = trimmedQuiet(fromHit(body), TRIMS.effect)
  const voice = trimmedQuiet(decodePath(rawPath(gruntRequest(grunt))), TRIMS.effect)
  const at = Math.round(RATE * grunt.atMs / 1000)
  const soundGain = LEVELS.effect.rms / rmsOf(sound)
  const voiceGain = LEVELS.effect.rms * grunt.level / rmsOf(voice)
  const out = new Float32Array(Math.max(sound.length, at + voice.length))
  sound.forEach((value, i) => { out[i] += value * soundGain })
  voice.forEach((value, i) => { out[at + i] += value * voiceGain })
  return faded(out.slice(0, Math.round(RATE * KILL_MS / 1000)), KILL_FADE_MS)
}

const fromHit = (samples) => {
  const first = samples.findIndex((value) => Math.abs(value) > peakOf(samples) * HIT_FLOOR)
  return first > 0 ? samples.slice(first) : samples
}

const decodeRaw = (request, shape) => decodePath(rawPath(request), shape)

const decodePath = (path, shape) => {
  if (!existsSync(path)) throw new Error(`missing ${path}: run fetch first`)
  const shaping = shape ? ['-af', shape] : []
  const bytes = execFileSync('ffmpeg', ['-v', 'error', '-i', path, ...shaping, '-ac', '1',
    '-ar', `${RATE}`, '-f', 'f32le', '-'], {maxBuffer: 64 * 1024 * 1024})
  return new Float32Array(bytes.buffer, bytes.byteOffset, bytes.length / 4)
}

const finished = (kind, samples) => {
  const trim = TRIMS[kind]
  return pcm(faded(levelled(trimmedQuiet(samples, trim), LEVELS[kind]), trim.fadeOutMs))
}

const trimmedQuiet = (samples, {floor, leadMs, tailMs}) => {
  const threshold = peakOf(samples) * floor
  const first = samples.findIndex((value) => Math.abs(value) > threshold)
  const last = samples.findLastIndex((value) => Math.abs(value) > threshold)
  if (first < 0) return samples
  const lead = Math.round(RATE * leadMs / 1000)
  const tail = Math.round(RATE * tailMs / 1000)
  return samples.slice(Math.max(0, first - lead), Math.min(samples.length, last + tail))
}

const levelled = (samples, {rms, peak}) => {
  const gain = Math.min(rms / rmsOf(samples), peak / peakOf(samples))
  return samples.map((value) => value * gain)
}

const faded = (samples, fadeOutMs) => {
  const fadeIn = Math.min(Math.round(RATE * EDGE_FADE_MS / 1000), samples.length >> 1)
  const fadeOut = Math.min(Math.round(RATE * fadeOutMs / 1000), samples.length >> 1)
  const out = Float32Array.from(samples)
  for (let i = 0; i < fadeIn; i++) out[i] *= i / fadeIn
  for (let i = 0; i < fadeOut; i++) out[out.length - 1 - i] *= (i / fadeOut) ** 2
  return out
}

const peakOf = (samples) => samples.reduce((most, value) => Math.max(most, Math.abs(value)), 0)

const rmsOf = (samples) => {
  const floor = peakOf(samples) * 0.05
  const loud = samples.filter((value) => Math.abs(value) > floor)
  return Math.sqrt(loud.reduce((total, value) => total + value * value, 0) / loud.length)
}

const pcm = (samples) => Int16Array.from(samples, (value) =>
  Math.max(-32768, Math.min(32767, Math.round(value * 32767))))

const bank = (entries) => {
  const sorted = [...entries].sort((a, b) => a.name < b.name ? -1 : a.name > b.name ? 1 : 0)
  const encoded = sorted.map(({samples}) => adpcmEncode(samples))
  const header = Buffer.alloc(HEADER_BYTES + ENTRY_BYTES * sorted.length)
  header.write('FTSB', 0)
  header.writeUInt16LE(1, 4)
  header.writeUInt16LE(sorted.length, 6)
  header.writeUInt32LE(RATE, 8)
  let offset = header.length
  sorted.forEach(({name, samples}, i) => {
    if (name.length >= NAME_BYTES) throw new Error(`${name}: name too long`)
    const at = HEADER_BYTES + ENTRY_BYTES * i
    header.write(name, at)
    header.writeUInt32LE(offset, at + NAME_BYTES)
    header.writeUInt32LE(samples.length, at + NAME_BYTES + 4)
    offset += encoded[i].length
  })
  return Buffer.concat([header, ...encoded])
}

const STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50,
  55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337,
  371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
  1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
  7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
  27086, 29794, 32767]
const INDEX_STEPS = [-1, -1, -1, -1, 2, 4, 6, 8]

const adpcmEncode = (samples) => {
  const out = Buffer.alloc(4 + (samples.length >> 1))
  const state = {predicted: samples[0] ?? 0, index: 0}
  out.writeInt16LE(state.predicted, 0)
  for (let i = 1; i < samples.length; i++) {
    const code = adpcmCode(state, samples[i])
    const at = 4 + ((i - 1) >> 1)
    out[at] |= (i - 1) & 1 ? code << 4 : code
  }
  return out
}

const adpcmCode = (state, sample) => {
  const step = STEPS[state.index]
  let difference = sample - state.predicted
  let code = 0
  if (difference < 0) {
    code = 8
    difference = -difference
  }
  if (difference >= step) code |= 4, difference -= step
  if (difference >= step >> 1) code |= 2, difference -= step >> 1
  if (difference >= step >> 2) code |= 1
  adpcmStep(state, code)
  return code
}

const adpcmStep = (state, code) => {
  const step = STEPS[state.index]
  let change = step >> 3
  if (code & 4) change += step
  if (code & 2) change += step >> 1
  if (code & 1) change += step >> 2
  const next = state.predicted + (code & 8 ? -change : change)
  state.predicted = Math.max(-32768, Math.min(32767, next))
  state.index = Math.max(0, Math.min(88, state.index + INDEX_STEPS[code & 7]))
}

const adpcmRoundTrip = (samples) => {
  const encoded = adpcmEncode(samples)
  const state = {predicted: encoded.readInt16LE(0), index: 0}
  const out = new Int16Array(samples.length)
  out[0] = state.predicted
  for (let i = 1; i < samples.length; i++) {
    const byte = encoded[4 + ((i - 1) >> 1)]
    adpcmStep(state, (i - 1) & 1 ? byte >> 4 : byte & 15)
    out[i] = state.predicted
  }
  return out
}

const wav = (samples) => {
  const data = Buffer.from(samples.buffer, samples.byteOffset, samples.length * 2)
  const header = Buffer.alloc(44)
  header.write('RIFF', 0)
  header.writeUInt32LE(36 + data.length, 4)
  header.write('WAVEfmt ', 8)
  header.writeUInt32LE(16, 16)
  header.writeUInt16LE(1, 20)
  header.writeUInt16LE(1, 22)
  header.writeUInt32LE(RATE, 24)
  header.writeUInt32LE(RATE * 2, 28)
  header.writeUInt16LE(2, 32)
  header.writeUInt16LE(16, 34)
  header.write('data', 36)
  header.writeUInt32LE(data.length, 40)
  return Buffer.concat([header, data])
}

await main(process.argv.slice(2))
