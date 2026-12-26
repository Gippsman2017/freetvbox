import {execFileSync} from 'node:child_process'
import {existsSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {CAPTION_TEXT, CARDS} from './script.mjs'
import {FPS, planScenes} from './plan.mjs'
import {BOLD, COLOUR, LAYOUT, buildCard, buildStage, measure, phoneScreen, roundAlpha, stageInput} from './stage.mjs'

const args = Object.fromEntries(process.argv.slice(2).map((arg) => arg.replace(/^--/, '').split('=')))
const VOICE = args.voice ?? 'eleven'
const WORK = process.env.FREETVBOX_WELCOME_WORK
const BADGE_SECONDS = 0.9
const KEY_COLOURS = {red: '0xff5a5f', green: '0x34c759', yellow: '0xffcc00', blue: '0x0a84ff'}

const main = () => {
  if (!WORK || !existsSync(WORK)) throw new Error('Set FREETVBOX_WELCOME_WORK to the work folder')
  const lines = JSON.parse(readFileSync(join(WORK, `vo-${VOICE}.json`), 'utf8'))
  const scenes = planScenes(lines)
  const total = scenes.at(-1).start + scenes.at(-1).duration
  const segments = join(WORK, 'segments', VOICE)
  mkdirSync(segments, {recursive: true})
  buildStage({work: WORK})
  cropWordmark()
  const shots = scenes.flatMap(splitShots)
  const files = shots.map((shot, index) => renderShot({shot, index, segments, last: index === shots.length - 1}))
  const list = join(segments, 'list.txt')
  writeFileSync(list, files.map((file) => `file '${file}'`).join('\n'))
  const video = join(segments, 'video.mp4')
  ffmpeg(['-f', 'concat', '-safe', '0', '-i', list, '-c', 'copy', video])
  const audio = mixVoice({scenes, total, out: join(segments, 'voice.wav')})
  const out = join(WORK, 'out')
  mkdirSync(out, {recursive: true})
  writeOutputs({video, audio, total, out, name: `freetvbox-welcome-${VOICE}`})
  writeFileSync(join(out, `freetvbox-welcome-${VOICE}.srt`), captions(scenes))
  writeFileSync(join(out, `freetvbox-welcome-${VOICE}-timing.json`), JSON.stringify(scenes, null, 2))
  console.log(`freetvbox-welcome-${VOICE}: ${total.toFixed(2)} s`)
}

const splitShots = (scene) => {
  const end = scene.start + scene.duration
  const bounds = scene.shots.length === scene.lines.length
    ? [scene.start, ...scene.lines.slice(1).map((line) => line.at), end]
    : scene.shots.map((_, i) => scene.start + (i * scene.duration) / scene.shots.length).concat(end)
  return scene.shots.map((shot, i) => {
    const from = snap(bounds[i])
    return {...shot, scene: scene.id, sceneStart: scene.start, from, duration: snap(bounds[i + 1]) - from}
  })
}

const renderShot = ({shot, index, segments, last}) => {
  const out = join(segments, `${String(index).padStart(2, '0')}-${shot.scene}.mp4`)
  const fades = [index === 0 ? 'fade=t=in:st=0:d=0.6' : null,
    last ? `fade=t=out:st=${(shot.duration - 1).toFixed(2)}:d=1` : null].filter(Boolean)
  const finish = [`fps=${FPS}`, 'format=yuv420p', ...fades].join(',')
  const encode = ['-t', shot.duration.toFixed(3), '-c:v', 'libx264', '-preset', 'medium', '-crf', '18',
    '-r', String(FPS), '-an', out]
  if (shot.card) {
    const card = buildCard({work: WORK, name: shot.card, card: CARDS[shot.card]})
    ffmpeg(['-loop', '1', '-framerate', String(FPS), '-i', card, '-vf', finish, ...encode])
    return out
  }
  const layout = shot.phone ? LAYOUT.withPhone : LAYOUT.tvOnly
  const offset = shot.from - shot.sceneStart
  const inputs = [...stageInput({work: WORK, phone: Boolean(shot.phone), from: shot.from}),
    '-ss', offset.toFixed(3), '-i', join(WORK, 'clips', `${shot.tour}.mp4`)]
  const {x, y, w, h} = layout.screen
  const graph = [`[1:v]tpad=stop_mode=clone:stop_duration=30,scale=${w}:${h}:flags=lanczos,setsar=1[s]`,
    `[0:v][s]overlay=${x}:${y}[l0]`]
  let label = 'l0'
  if (shot.phone) {
    inputs.push('-loop', '1', '-framerate', String(FPS), '-i', phoneScreen({work: WORK, file: shot.phone}))
    graph.push(`[${label}][2:v]overlay=${layout.phone.x}:${layout.phone.y}[l1]`)
    label = 'l1'
  }
  const badges = badgeWindows({shot, offset})
  badges.forEach(({image, enable}, i) => {
    const input = inputs.filter((item) => item === '-i').length
    inputs.push('-loop', '1', '-framerate', String(FPS), '-i', image)
    const next = `b${i}`
    const centre = x + w / 2
    graph.push(`[${label}][${input}:v]overlay=${centre}-w/2:${y + h + 26}:enable='${enable}'[${next}]`)
    label = next
  })
  graph.push(`[${label}]${finish}[v]`)
  ffmpeg([...inputs, '-filter_complex', graph.join(';'), '-map', '[v]', ...encode])
  return out
}

const badgeWindows = ({shot, offset}) => {
  const file = join(WORK, 'clips', `${shot.tour}.keys`)
  if (!existsSync(file)) return []
  const presses = readFileSync(file, 'utf8').trim().split('\n').filter(Boolean).map((row) => {
    const [ms, ...name] = row.split(' ')
    return {at: Number(ms) / 1000 - offset, name: name.join(' ')}
  })
  const windows = presses.map((press, i) => {
    const next = presses[i + 1]?.at ?? Infinity
    return {...press, until: Math.min(press.at + BADGE_SECONDS, next)}
  }).filter(({at, until}) => until > 0 && at < shot.duration)
  const names = [...new Set(windows.map(({name}) => name))]
  return names.map((name) => ({
    image: badge(name),
    enable: windows.filter((window) => window.name === name)
      .map(({at, until}) => `between(t,${Math.max(0, at).toFixed(2)},${until.toFixed(2)})`).join('+'),
  }))
}

const badge = (name) => {
  const dir = join(WORK, 'badges')
  mkdirSync(dir, {recursive: true})
  const out = join(dir, `${name.replace(/[^a-z0-9]+/gi, '-')}.png`)
  if (existsSync(out)) return out
  const height = 64
  const dot = KEY_COLOURS[name]
  const textWidth = dot ? 0 : measure({value: name, font: BOLD, size: 34})
  const width = dot ? 120 : Math.max(height, textWidth + 56)
  const pill = `color=${COLOUR.surface}:s=${width}x${height},format=rgba,`
    + `geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='${roundAlpha({w: width, h: height, r: height / 2})}'`
  const face = dot
    ? `,geq=r='if(lte(hypot(X-${width / 2},Y-${height / 2}),20),${hex(dot, 16)},r(X,Y))'`
      + `:g='if(lte(hypot(X-${width / 2},Y-${height / 2}),20),${hex(dot, 8)},g(X,Y))'`
      + `:b='if(lte(hypot(X-${width / 2},Y-${height / 2}),20),${hex(dot, 0)},b(X,Y))':a='alpha(X,Y)'`
    : `,drawtext=fontfile='${BOLD}':text='${name.replace(/'/g, '')}':fontsize=34:fontcolor=${COLOUR.text1}`
      + ':x=(w-text_w)/2:y=(h-text_h)/2'
  ffmpeg(['-f', 'lavfi', '-i', `${pill}${face}`, '-frames:v', '1', out])
  return out
}

const hex = (colour, shift) => (Number(colour) >> shift) & 0xff

const cropWordmark = () => {
  const mark = join(WORK, 'intro', 'wordmark.png')
  if (existsSync(mark)) return
  mkdirSync(join(WORK, 'intro'), {recursive: true})
  ffmpeg(['-ss', '1.28', '-i', join(WORK, 'clips', 'welcome.mp4'), '-frames:v', '1',
    '-vf', 'crop=900:190:515:458', mark])
}

const mixVoice = ({scenes, total, out}) => {
  const lines = scenes.flatMap((scene) => scene.lines)
  const inputs = lines.flatMap((line) => ['-i', line.file])
  const delays = lines.map((line, i) => {
    const ms = Math.round(line.at * 1000)
    return `[${i}:a]aresample=48000,aformat=channel_layouts=mono,adelay=${ms}:all=1[a${i}]`
  })
  const mix = `${lines.map((_, i) => `[a${i}]`).join('')}amix=inputs=${lines.length}:normalize=0,`
    + `apad=whole_dur=${total.toFixed(3)},atrim=0:${total.toFixed(3)},loudnorm=I=-16:TP=-1.5:LRA=11[out]`
  ffmpeg([...inputs, '-filter_complex', [...delays, mix].join(';'), '-map', '[out]', '-ar', '48000', out])
  return out
}

const writeOutputs = ({video, audio, total, out, name}) => {
  const full = join(out, `${name}-1080p.mp4`)
  ffmpeg(['-i', video, '-i', audio, '-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k',
    '-ac', '2', '-t', total.toFixed(3), '-movflags', '+faststart', full])
  ffmpeg(['-i', full, '-vf', 'scale=1280:720:flags=lanczos', '-c:v', 'libx264', '-preset', 'slow', '-crf', '26',
    '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '96k', '-movflags', '+faststart', join(out, `${name}-720p.mp4`)])
  ffmpeg(['-i', full, '-vf', 'scale=1280:720:flags=lanczos', '-c:v', 'libx264', '-profile:v', 'high',
    '-level', '4.0', '-preset', 'slow', '-crf', '24', '-maxrate', '3000k', '-bufsize', '3000k', '-g', '25',
    '-pix_fmt', 'yuv420p', '-c:a', 'mp2', '-b:a', '192k', '-ar', '48000', '-ac', '2',
    '-f', 'mpegts', '-mpegts_flags', '+resend_headers', join(out, `${name}.ts`)])
}

const captions = (scenes) => scenes.flatMap((scene) => scene.lines).map((line, i) =>
  `${i + 1}\n${stamp(line.at)} --> ${stamp(line.at + line.duration)}\n${CAPTION_TEXT(line.text)}\n`).join('\n')

const stamp = (seconds) => {
  const ms = Math.round(seconds * 1000)
  const pad = (value, size = 2) => String(value).padStart(size, '0')
  return `${pad(Math.floor(ms / 3600000))}:${pad(Math.floor(ms / 60000) % 60)}:${pad(Math.floor(ms / 1000) % 60)},${pad(ms % 1000, 3)}`
}

const snap = (seconds) => Math.round(seconds * FPS) / FPS

const ffmpeg = (list) => execFileSync('ffmpeg', ['-y', '-hide_banner', '-loglevel', 'error', ...list],
  {stdio: ['ignore', 'inherit', 'inherit']})

main()
