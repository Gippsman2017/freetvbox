import {execFileSync} from 'node:child_process'
import {shieldMarkCut} from './racer-v2-cuts.mjs'

const writePng = ({rgba, w, h}, file) => execFileSync('ffmpeg', ['-v', 'error', '-y', '-f',
  'rawvideo', '-pix_fmt', 'rgba', '-s', `${w}x${h}`, '-i', '-', file], {input: rgba})

const [raw, outFile] = process.argv.slice(2)
if (!raw || !outFile) throw new Error('Usage: node ui/art/cut-racer-shield-mark.mjs <raw> <png>')
writePng(shieldMarkCut(raw), outFile)
