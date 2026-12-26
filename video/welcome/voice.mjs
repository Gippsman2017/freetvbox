import {execFileSync} from 'node:child_process'
import {existsSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {ELEVEN, SAY_VOICE, SCENES, SPOKEN_TEXT} from './script.mjs'
import {TRIM_SILENCE, probeSeconds, voiceLines} from './voice-lines.mjs'
import {cachedFile, requestHash, scribe, synth} from './eleven/eleven.mjs'

const HERE = new URL('./', import.meta.url).pathname
const WORK = process.env.FREETVBOX_WELCOME_WORK
const args = process.argv.slice(2)
const VOICE = args.find((arg) => !arg.startsWith('--')) ?? 'say'
const DRY_RUN = args.includes('--dry-run')
const CHECK = args.includes('--check')

const main = async () => {
  if (!WORK) throw new Error('Set FREETVBOX_WELCOME_WORK to the work folder')
  const takesFile = join(HERE, 'eleven', 'takes.json')
  const takes = existsSync(takesFile) ? JSON.parse(readFileSync(takesFile, 'utf8')) : {}
  const requests = voiceLines(SCENES).map((line) => ({line, text: SPOKEN_TEXT(line.text), take: takes[line.id] ?? 0}))
  if (DRY_RUN) return printPlan({requests})
  const dir = join(WORK, 'vo', VOICE)
  mkdirSync(dir, {recursive: true})
  const out = []
  for (const request of requests) out.push(await renderLine({...request, dir}))
  writeFileSync(join(WORK, `vo-${VOICE}.json`), JSON.stringify(out, null, 2))
  const total = out.reduce((sum, line) => sum + line.duration, 0)
  console.log(`${out.length} lines, ${total.toFixed(1)} s of speech`)
}

const renderLine = async ({line, text, take, dir}) => {
  const file = join(dir, `${line.id}.wav`)
  const source = VOICE === 'eleven' ? await elevenSource({text, take}) : saySource({text, dir, id: line.id})
  execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-i', source.file, '-af', TRIM_SILENCE, '-ar', '48000', '-ac', '1', file])
  const duration = probeSeconds(file)
  const heard = CHECK && VOICE === 'eleven' ? (await scribe(source.file)).text : null
  console.log(`${line.id} ${source.note} ${duration.toFixed(2)}s`)
  if (heard) console.log(`  heard: ${heard}`)
  return {...line, file, duration, heard}
}

const elevenSource = async ({text, take}) => {
  const {file, cached, chars} = await synth({...ELEVEN, text, take})
  return {file, note: cached ? 'cached' : `new (${chars} credits)`}
}

const saySource = ({text, dir, id}) => {
  const file = join(dir, `${id}.aiff`)
  execFileSync('say', ['-v', SAY_VOICE, '-r', process.env.SAY_RATE ?? '175', '-o', file, text])
  return {file, note: 'say'}
}

const printPlan = ({requests}) => {
  const fresh = requests.filter(({text, take}) => !existsSync(cachedFile(requestHash({...ELEVEN, text, take}).hash)))
  const characters = fresh.reduce((sum, {text}) => sum + text.length, 0)
  requests.forEach(({line, text}) => console.log(`${line.id}: ${text}`))
  console.log(`${requests.length} lines, ${fresh.length} not cached, about ${characters} credits`)
}

await main()
