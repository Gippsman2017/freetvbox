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
const OUT = join(REPO, 'build/voice-audition')
const API = 'https://api.elevenlabs.io/v1'
const MODEL = 'eleven_v4'
const SETTINGS = {stability: 0.5, similarity_boost: 0.75, use_speaker_boost: true}
const BEFORE = 'And here it comes, the whole crowd is on its feet...'
const AFTER = 'The crowd goes wild!'
const TAG = '[excited]'
const FORMAT = 'mp3_44100_128'
const PITCH_RATE = 16000
export const VOICES = [
  {name: 'Steve Hogan', note: 'library, Australian', id: '9B2Vd5yQ7rKaqNmzGdy1'},
  {name: 'Maurice', note: 'library, Australian', id: 'NuKmd2SdjmAFaiRGFW7W'},
  {name: 'John', note: 'library, Australian', id: 'aYIHaVW2uuV2iGj07rJH'},
  {name: 'Nigel', note: 'library, Australian', id: 'zbod282p00fUaynRSnne'},
  {name: 'Brad', note: 'library, Australian', id: 'MeZIM6TY8r8zEtHJpRUs'},
  {name: 'Brian', note: 'premade, American', id: 'nPczCjzI2devNBz1zQrb'},
  {name: 'Adam', note: 'premade, American', id: 'pNInz6obpgDQGcFmaJgB'},
  {name: 'Bill', note: 'premade, American', id: 'pqHfZKP75CvOlQylNhV4'},
  {name: 'Callum', note: 'premade, American', id: 'N2lVS1w4EtoT3dr4eOWO'},
  {name: 'Charlie', note: 'premade, Australian', id: 'IKne3meq5aSn9XLyUdCD'},
]
export const LINES = ["That's par!", 'Hole in one!', 'What a shot!']

const main = async ([mode = 'fetch']) => {
  if (mode === 'fetch') return fetchAll()
  return measureAll()
}

const fetchAll = async () => {
  for (const voice of VOICES) {
    for (const text of LINES) {
      const path = await synth(voice.id, text)
      console.log(`${voice.name.padEnd(12)} ${text.padEnd(14)} heard "${await transcribe(path)}"`)
    }
  }
}

const measureAll = () => {
  mkdirSync(OUT, {recursive: true})
  const rows = VOICES.map((voice) => {
    const clips = LINES.map((text) => {
      const path = rawPath(voice.id, text)
      const heard = JSON.parse(readFileSync(`${path}.stt.json`, 'utf8')).text
      return {text, heard, path, ...pitchStats(decoded(path))}
    })
    const median = (key) => clips.map((clip) => clip[key]).sort((a, b) => a - b)[1]
    return {...voice, clips, pitchHz: median('median'), rangeSemitones: median('range'),
      accurate: clips.every(({text, heard}) => words(text) === words(heard))}
  })
  writeFileSync(join(OUT, 'audition.json'), `${JSON.stringify(rows, null, 2)}\n`)
  for (const row of rows) {
    console.log(`${row.name.padEnd(12)} pitch ${row.pitchHz} Hz, range ${row.rangeSemitones} ` +
      `semitones, words ${row.accurate ? 'right' : 'WRONG'}: ` +
      row.clips.map(({heard}) => `"${heard}"`).join(' '))
  }
}

const requestKey = (voice, text) => ({voice, model: MODEL, settings: SETTINGS,
  text: `${TAG} ${text}`, seed: 1000, format: FORMAT, before: BEFORE, after: AFTER})

export const auditionPath = (voice, text) => rawPath(voice, text)

const rawPath = (voice, text) => {
  const hash = createHash('sha256').update(JSON.stringify(requestKey(voice, text))).digest('hex')
  return join(RAW, `${hash.slice(0, 20)}.mp3`)
}

const synth = async (voice, text) => {
  const path = rawPath(voice, text)
  if (existsSync(path)) return path
  const key = requestKey(voice, text)
  const response = await fetch(`${API}/text-to-speech/${voice}?output_format=${FORMAT}`, {
    method: 'POST', headers: {'xi-api-key': process.env.ELEVENLABS_API_KEY,
      'Content-Type': 'application/json'},
    body: JSON.stringify({text: key.text, model_id: MODEL, voice_settings: SETTINGS, seed: 1000,
      apply_text_normalization: 'off', previous_text: BEFORE, next_text: AFTER}),
  })
  if (!response.ok) throw new Error(`ElevenLabs ${response.status}: ${await response.text()}`)
  writeFileSync(path, Buffer.from(await response.arrayBuffer()))
  writeFileSync(`${path}.json`, `${JSON.stringify(key, null, 2)}\n`)
  appendFileSync(LEDGER, `${JSON.stringify({file: path.split('/').pop(), audition: true, ...key,
    credits: Number(response.headers.get('character-cost') ?? 0), at: new Date().toISOString()})}\n`)
  return path
}

const transcribe = async (path) => {
  const out = `${path}.stt.json`
  if (existsSync(out)) return JSON.parse(readFileSync(out, 'utf8')).text
  const form = new FormData()
  form.append('model_id', 'scribe_v1')
  form.append('language_code', 'en')
  form.append('file', new Blob([readFileSync(path)]), 'clip.mp3')
  const response = await fetch(`${API}/speech-to-text`, {method: 'POST',
    headers: {'xi-api-key': process.env.ELEVENLABS_API_KEY}, body: form})
  if (!response.ok) throw new Error(`ElevenLabs STT ${response.status}: ${await response.text()}`)
  const json = await response.json()
  writeFileSync(out, JSON.stringify(json))
  return json.text
}

const decoded = (path) => {
  const bytes = execFileSync('ffmpeg', ['-v', 'error', '-i', path, '-ac', '1', '-ar',
    `${PITCH_RATE}`, '-f', 'f32le', '-'], {maxBuffer: 1 << 26})
  return new Float32Array(bytes.buffer, bytes.byteOffset, bytes.length / 4)
}

const pitchStats = (samples) => {
  const frame = 640
  const pitches = []
  for (let start = 0; start + frame * 2 < samples.length; start += 160) {
    const pitch = framePitch(samples, start, frame)
    if (pitch) pitches.push(pitch)
  }
  pitches.sort((a, b) => a - b)
  const at = (share) => pitches[Math.floor(share * (pitches.length - 1))] ?? 0
  return {median: Math.round(at(0.5)), range: +(12 * Math.log2(at(0.9) / at(0.1))).toFixed(1)}
}

const framePitch = (samples, start, frame) => {
  let energy = 0
  for (let i = 0; i < frame; i++) energy += samples[start + i] ** 2
  if (Math.sqrt(energy / frame) < 0.02) return 0
  const lowest = Math.round(PITCH_RATE / 400)
  const highest = Math.round(PITCH_RATE / 55)
  let running = 0
  let previous = 1
  for (let lag = 1; lag <= highest; lag++) {
    let difference = 0
    for (let i = 0; i < frame; i++) difference += (samples[start + i] - samples[start + i + lag]) ** 2
    running += difference
    const normalised = difference * lag / running
    if (lag > lowest && normalised < 0.2 && normalised > previous) return PITCH_RATE / (lag - 1)
    previous = normalised
  }
  return 0
}

const words = (text) => text.toLowerCase().replace(/[^a-z ]/g, '').split(/\s+/).filter(Boolean)
  .join(' ')

if (process.argv[1] === fileURLToPath(import.meta.url)) await main(process.argv.slice(2))
