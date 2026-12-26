import {createHash} from 'node:crypto'
import {existsSync} from 'node:fs'
import {appendFile, mkdir, readFile, writeFile} from 'node:fs/promises'
import {join} from 'node:path'

const HERE = new URL('./', import.meta.url).pathname
const CACHE = join(HERE, 'cache')
const LEDGER = join(HERE, 'ledger.jsonl')
const API = 'https://api.elevenlabs.io/v1'
const FORMAT = 'mp3_44100_128'

export const requestHash = ({voice, model, settings, text, take = 0}) => {
  const key = JSON.stringify(take
    ? {voice, model, settings, text, FORMAT, take}
    : {voice, model, settings, text, FORMAT})
  return {key, hash: createHash('sha256').update(key).digest('hex').slice(0, 20)}
}

export const cachedFile = (hash) => join(CACHE, `${hash}.mp3`)

export const synth = async ({voice, model, settings, text, take = 0}) => {
  const {key, hash} = requestHash({voice, model, settings, text, take})
  const file = cachedFile(hash)
  if (existsSync(file)) return {file, cached: true, hash}
  if (!process.env.ELEVENLABS_API_KEY) throw new Error('Set ELEVENLABS_API_KEY first')
  await mkdir(CACHE, {recursive: true})
  const response = await fetch(`${API}/text-to-speech/${voice}?output_format=${FORMAT}`, {
    method: 'POST',
    headers: {'xi-api-key': process.env.ELEVENLABS_API_KEY, 'Content-Type': 'application/json'},
    body: JSON.stringify({text, model_id: model, voice_settings: settings}),
  })
  if (!response.ok) throw new Error(`ElevenLabs TTS ${response.status}: ${await response.text()}`)
  await writeFile(file, Buffer.from(await response.arrayBuffer()))
  const chars = response.headers.get('character-cost') ?? response.headers.get('x-character-count')
  const row = {hash, voice, model, settings, text, chars, len: text.length, at: new Date().toISOString()}
  await appendFile(LEDGER, `${JSON.stringify(row)}\n`)
  await writeFile(`${file}.json`, key)
  return {file, cached: false, hash, chars}
}

export const scribe = async (file) => {
  const out = `${file}.stt.json`
  if (existsSync(out)) return JSON.parse(await readFile(out, 'utf8'))
  if (!process.env.ELEVENLABS_API_KEY) throw new Error('Set ELEVENLABS_API_KEY first')
  const form = new FormData()
  form.append('model_id', 'scribe_v1')
  form.append('language_code', 'en')
  form.append('file', new Blob([await readFile(file)]), 'clip.mp3')
  const response = await fetch(`${API}/speech-to-text`, {
    method: 'POST', headers: {'xi-api-key': process.env.ELEVENLABS_API_KEY}, body: form,
  })
  if (!response.ok) throw new Error(`ElevenLabs STT ${response.status}: ${await response.text()}`)
  const result = await response.json()
  await writeFile(out, JSON.stringify(result))
  return result
}
