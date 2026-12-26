import {execFileSync} from 'node:child_process'
import {join} from 'node:path'

const ART = new URL('.', import.meta.url).pathname
const TILE = 768
const QUALITY = 88
const SOURCES = {coast: 'r8-racer-ground-coast-1.png', desert: 'r5-golf-sand-1.png',
  forest: 'r8-racer-ground-forest-1.png', city: 'r8-racer-ground-city-1.png',
  snow: 'r8-racer-ground-snow-1.png'}

const buildRacerGround = raw => Object.entries(SOURCES).forEach(([land, file]) => {
  const ppm = execFileSync('ffmpeg', ['-v', 'error', '-i', join(raw, file), '-vf',
    `scale=${TILE}:${TILE}:flags=lanczos`, '-f', 'image2pipe', '-vcodec', 'ppm', '-'],
  {maxBuffer: 1 << 28})
  execFileSync('cjpeg', ['-quality', String(QUALITY), '-optimize', '-outfile',
    join(ART, 'fields', `ground-${land}.jpg`)], {input: ppm})
})

buildRacerGround(process.argv[2])
