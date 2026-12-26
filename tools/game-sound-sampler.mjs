import {execFileSync} from 'node:child_process'
import {mkdirSync, writeFileSync} from 'node:fs'
import {dirname, join} from 'node:path'
import {fileURLToPath} from 'node:url'

const REPO = join(dirname(fileURLToPath(import.meta.url)), '..')
const OUT = join(REPO, 'build/game-sound-sampler')
const FONT = join(REPO, 'ui/fonts/Figtree-Bold.ttf')
const CARD_SECONDS = 2
const TITLES = {
  golf: 'Mini golf', tennis: 'Tennis', racer: 'Racer', snake: 'Snake', bricks: 'Bricks',
  runner: 'Runner',
}

const PACK_EFFECTS = {
  golf: ['hit', 'wall', 'drop', 'splash', 'chip'], tennis: ['hit', 'smash', 'wall'],
  racer: ['crash', 'eat'], snake: ['eat'], bricks: ['brick', 'hit'], runner: ['chip'],
}
const PAIR_GAP_MS = 700
const PAIR_STEP_MS = 1800

const effect = (ms, name) => ({ms, kind: 'e', name})
const synthOnly = (ms, name) => ({ms, kind: 's', name})
const cue = (ms, name, take = 0) => ({ms, kind: 'v', name, take})
const end = (ms) => ({ms, kind: 'end', name: '-'})

const SCRIPTS = {
  golf: [
    effect(0, 'hit'), effect(900, 'wall'), effect(1500, 'wall'), effect(2600, 'drop'),
    cue(3000, 'v-par'), cue(3000, 'c-clap'),
    effect(6000, 'hit'), effect(7000, 'drop'), cue(7400, 'v-birdie'), cue(7400, 'c-applause'),
    effect(10800, 'hit'), effect(11400, 'chip'), cue(11500, 'v-great-shot'),
    effect(13000, 'splash'), cue(13200, 'c-ooh'),
    effect(15500, 'hit'), effect(16400, 'drop'), cue(16800, 'v-hole-in-one'),
    cue(16800, 'c-applause', 1),
    ...moreTakes(20200, [['v-par', 3], ['v-birdie', 3], ['v-great-shot', 4],
      ['v-hole-in-one', 3], ['c-clap', 2], ['c-ooh', 2]]),
  ],
  tennis: [
    effect(0, 'serve'), effect(600, 'hit'), effect(1100, 'wall'), effect(1600, 'hit'),
    effect(2200, 'smash'), effect(2800, 'point'), cue(2800, 'c-cheer'),
    cue(2800, 'v-what-a-shot'),
    effect(5200, 'serve'), effect(5800, 'hit'), effect(6400, 'lose'), cue(6400, 'v-out'),
    effect(9000, 'serve'), effect(9600, 'hit'), effect(10300, 'point'), cue(10300, 'c-cheer', 1),
    cue(10300, 'v-match-point'),
    effect(13400, 'hit'), effect(14000, 'win'), cue(14000, 'v-game'), cue(14000, 'c-applause'),
    ...moreTakes(18000, [['v-out', 3], ['v-game', 3], ['v-match-point', 3],
      ['v-what-a-shot', 4], ['c-applause', 2]]),
  ],
  racer: [
    effect(0, 'serve'), cue(200, 'v-lets-go'), effect(1800, 'shift-up'), effect(2300, 'shift-up'),
    effect(2800, 'shift-down'), effect(3400, 'hop'), cue(3400, 'v-shield'), effect(5000, 'wall'),
    effect(6000, 'life'), cue(6000, 'v-extra-life'), effect(7600, 'crash'), effect(9200, 'point'),
    cue(9200, 'v-stage-clear'), cue(9200, 'c-roar'),
    ...moreTakes(13000, [['v-lets-go', 3], ['v-shield', 3], ['v-extra-life', 3],
      ['v-stage-clear', 3], ['c-roar', 2]]),
  ],
  snake: [
    effect(0, 'serve'), effect(800, 'eat'), effect(2000, 'eat'), effect(2600, 'serve'),
    cue(2600, 'v-challenger'), cue(2600, 'c-hiss'), effect(4400, 'eat'),
    cue(4400, 'v-level-up'), effect(6200, 'eat'), cue(6200, 'c-hiss', 1),
    ...moreTakes(8500, [['v-challenger', 3], ['v-level-up', 3]]),
  ],
  bricks: [
    effect(0, 'serve'), effect(500, 'hit'), effect(900, 'brick'), effect(1200, 'wall'),
    effect(1500, 'brick'), effect(1800, 'brick'), cue(1800, 'v-nice'),
    effect(3600, 'lose'), cue(3600, 'c-ooh'), effect(6000, 'lose'), cue(6000, 'c-ooh', 1),
    cue(6000, 'v-last-ball'),
    effect(9000, 'brick'), effect(9300, 'point'), cue(9300, 'v-round-clear'), cue(9300, 'c-cheer'),
    ...moreTakes(12800, [['v-nice', 3], ['v-last-ball', 3], ['v-round-clear', 3],
      ['c-cheer', 2]]),
  ],
  runner: [
    effect(0, 'jump'), effect(700, 'chip'), effect(1200, 'chip'), effect(2000, 'lose'),
    cue(2000, 'v-come-on'), effect(4300, 'point'), cue(4300, 'v-you-did-it'),
    effect(6800, 'point'), cue(6800, 'v-new-best'), cue(6800, 'c-cheer'),
    ...moreTakes(9800, [['v-come-on', 3], ['v-you-did-it', 3], ['v-new-best', 3],
      ['c-cheer', 2]]),
  ],
}

function moreTakes(from, lines) {
  const events = []
  let ms = from
  for (const [name, takes] of lines) {
    for (let take = 1; take < takes; take++) {
      events.push(cue(ms, name, take))
      ms += name.startsWith('c-') ? 2600 : 1300
    }
  }
  events.push(end(ms + 2000))
  return events
}

const main = ([mode = 'all']) => {
  mkdirSync(OUT, {recursive: true})
  if (mode !== 'video') renderAudio()
  if (mode !== 'audio') renderVideo()
}

const renderAudio = () => {
  node(['tools/game-sounds.mjs', '--c', 'build/generated/sound_clips.c'])
  node(['tools/game-music.mjs', '--c', 'build/generated/game_music.c'])
  const sampler = join(OUT, 'sampler')
  run('cc', ['-std=gnu11', '-O2', '-Ifreetvboxd', '-o', sampler, 'tools/game-sound-sampler.c',
    'freetvboxd/sound_pack.c', 'freetvboxd/sound_cues.c', 'freetvboxd/sound_mix.c',
    'freetvboxd/sound_adpcm.c',
    'freetvboxd/sound_ring.c', 'freetvboxd/sound_music.c', 'freetvboxd/sound_engine.c',
    'build/generated/sound_clips.c', 'build/generated/game_music.c', '-lm'])
  for (const game of Object.keys(SCRIPTS)) renderGame(sampler, game)
}

const renderVideo = () => {
  const sections = Object.keys(SCRIPTS).map(section)
  const list = join(OUT, 'sections.txt')
  writeFileSync(list, sections.map((path) => `file '${path}'\n`).join(''))
  run('ffmpeg', ['-y', '-v', 'error', '-f', 'concat', '-safe', '0', '-i', list, '-c', 'copy',
    join(OUT, 'game-sounds-sampler.mp4')])
  console.log(join(OUT, 'game-sounds-sampler.mp4'))
}

const renderGame = (sampler, game) => {
  const script = join(OUT, `${game}.txt`)
  writeFileSync(script, withPairs(game).map(({ms, kind, name, take = 0}) =>
    `${ms} ${kind} ${name} ${take}\n`).join(''))
  run(sampler, [`ui/art/sounds/${game}.snd`, script, join(OUT, `${game}.wav`), game])
}

const withPairs = (game) => {
  const pairs = PACK_EFFECTS[game].flatMap((name, i) => [
    synthOnly(i * PAIR_STEP_MS, name), effect(i * PAIR_STEP_MS + PAIR_GAP_MS, name),
  ])
  const shift = PACK_EFFECTS[game].length * PAIR_STEP_MS + 1000
  return [...pairs, ...SCRIPTS[game].map((event) => ({...event, ms: event.ms + shift}))]
}

const section = (game) => {
  const wav = join(OUT, `${game}.wav`)
  const padded = join(OUT, `${game}-padded.wav`)
  run('ffmpeg', ['-y', '-v', 'error', '-i', wav, '-af', `adelay=${CARD_SECONDS * 1000}:all=1`,
    padded])
  const video = join(OUT, `${game}.mp4`)
  const text = `drawtext=fontfile=${FONT}:text='${TITLES[game]}':fontcolor=white:fontsize=96:` +
    'x=(w-text_w)/2:y=(h-text_h)/2-40,' +
    `drawtext=fontfile=${FONT}:text='Each effect old then new, then play':` +
    'fontcolor=0x9aa4b2:' +
    'fontsize=40:x=(w-text_w)/2:y=(h-text_h)/2+60'
  run('ffmpeg', ['-y', '-v', 'error', '-f', 'lavfi', '-i', 'color=c=0x0b0f17:s=1280x720:r=25',
    '-i', padded, '-vf', text, '-shortest', '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-c:a',
    'aac', '-b:a', '160k', '-ar', '48000', video])
  return video
}

const node = (args) => run(process.execPath, args)

const run = (command, args) => execFileSync(command, args, {cwd: REPO, stdio: 'inherit'})

main(process.argv.slice(2))
