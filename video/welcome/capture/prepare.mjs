import {mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {planScenes, timingHeader} from '../plan.mjs'
import {writeAssets} from './assets.mjs'
import {writeTour} from './fictional.mjs'

const [work, voice = 'eleven'] = process.argv.slice(2)
const tour = join(work, 'tour')
mkdirSync(tour, {recursive: true})
await writeAssets(join(work, 'samples'))
writeTour(tour)
const lines = JSON.parse(readFileSync(join(work, `vo-${voice}.json`), 'utf8'))
writeFileSync(join(tour, 'tour-timing.h'), timingHeader(planScenes(lines)))
