import {execFileSync} from 'node:child_process'
import {mkdirSync} from 'node:fs'
import {join} from 'node:path'
import {CHANNELS} from './fictional.mjs'

const TILE_FONT = '/System/Library/Fonts/Helvetica.ttc'
const TILE_SIZE = '320x180'

const SCENERY = {
  hills: {
    sky: ['70+180*Y/450', '130+70*Y/450', '215-60*Y/450'],
    edge: '420+40*sin(X/150)+20*sin(X/47)',
    ground: ['50+20*sin(X/200)', '105+20*sin(X/200)', '80'],
  },
  coast: {
    sky: ['250-120*Y/400', '150-40*Y/400', '120+40*Y/400'],
    edge: '400',
    ground: ['20+30*Y/720+12*sin(Y/3)', '70+40*Y/720+12*sin(Y/3)', '120+30*Y/720+12*sin(Y/3)'],
  },
  kitchen: {
    sky: ['200-40*Y/500', '170-40*Y/500', '140-30*Y/500'],
    edge: '470',
    ground: ['120+10*sin(X/30)', '80+8*sin(X/30)', '50'],
  },
}

export const writeAssets = async (samples) => {
  mkdirSync(join(samples, 'logos'), {recursive: true})
  writeLogos(samples)
  Object.entries(SCENERY).forEach(([name, scenery]) => writeScenery({samples, name, scenery}))
  ffmpeg(['-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '1280x720', '-i', join(samples, 'tv-hills.rgb'),
    '-frames:v', '1', '-c:v', 'ppm', '-f', 'image2', join(samples, 'picture.ppm')])
}

const writeLogos = (samples) => {
  CHANNELS.forEach(({number, name}) => {
    const out = join(samples, 'logos', `${number}.png`)
    writeTile({out, number, initials: initialsOf(name)})
  })
}

const initialsOf = (name) => name.split(' ').filter((word) => word !== 'HD').map((word) => word[0]).join('')

const tileColour = (number) => {
  const hue = (number * 47) % 360
  const channel = (offset) => {
    const k = (offset + hue / 30) % 12
    return Math.round(255 * (0.4 - 0.25 * Math.max(-1, Math.min(k - 3, 9 - k, 1))))
  }
  return [0, 8, 4].map(channel).map((value) => value.toString(16).padStart(2, '0')).join('')
}

const writeTile = ({out, number, initials}) => ffmpeg([
  '-f', 'lavfi', '-i', `color=c=0x${tileColour(number)}:s=${TILE_SIZE}`, '-frames:v', '1',
  '-vf', `drawtext=fontfile=${TILE_FONT}:text='${initials}':fontcolor=white:fontsize=96`
    + ':x=(w-text_w)/2:y=(h-text_h)/2', out])

const writeScenery = ({samples, name, scenery}) => {
  const [r, g, b] = [0, 1, 2].map((i) => `if(lt(Y,${scenery.edge}),${scenery.sky[i]},${scenery.ground[i]})`)
  ffmpeg(['-f', 'lavfi', '-i', 'nullsrc=s=1280x720,format=rgb24', '-frames:v', '1',
    '-vf', `geq=r='${r}':g='${g}':b='${b}',gblur=sigma=1.4`,
    '-f', 'rawvideo', '-pix_fmt', 'rgb24', join(samples, `tv-${name}.rgb`)])
}

const ffmpeg = (list) => execFileSync('ffmpeg', ['-y', '-hide_banner', '-loglevel', 'error', ...list])

if (import.meta.url === `file://${process.argv[1]}`) await writeAssets(process.argv[2])
