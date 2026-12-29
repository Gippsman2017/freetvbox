import {dvrEntry, write} from './uninstall-fixtures.js'

const DRIVE = 'tmp/sda1'
const PVR = `${DRIVE}/PVR`
const DATA = `${DRIVE}/freetvbox`
const ENTRIES = `${DATA}/alpine/var/lib/tvheadend/dvr/log`
const IMPORTED = `${DATA}/alpine/recordings/Imported`

export const OLD_RECORDINGS = 12
export const SET_ASIDE = 2
export const OTHER_BYTES = 600000

export const OLD_FILES = [
  ...Array.from({length: OLD_RECORDINGS}, (_, index) => index + 1).flatMap((number) =>
    ['mpg', 'mda', 'nav'].map((kind) => `${PVR}/record${number}.${kind}`)),
  `${PVR}/record60.mda`,
  `${PVR}/delete_record61.mda_1765000000`,
  `${PVR}/fetch-originals/record99.mda`,
  `${PVR}/fetch-originals/record99.nav`,
  `${PVR}/fetch-originals/imported-Café's "night" - S01E01 - 2026-02-19.ts`,
  `${PVR}/fetch-originals/relink-0123abcd.ts`,
]

export const fillDrive = ({root, videoBytes = 5000}) => {
  for (const file of OLD_FILES) {
    write(root, file, /(mpg|ts)$/.test(file) ? Buffer.alloc(videoBytes, file) : `details of ${file}`)
  }
  write(root, 'root/freetvbox/boot.sh', '#!/bin/sh\n')
  write(root, `${PVR}/.MediaIndexFILE`, 'index of Fetch')
  write(root, `${PVR}/dlna.txt`, 'list of Fetch')
  write(root, `${PVR}/record.txt`, 'not a recording')
  write(root, `${PVR}/my record5.mpg`, 'not a name of Fetch')
  write(root, `${PVR}/record5.mpg.keep/inside.mpg`, 'a folder')
  write(root, `${DRIVE}/hyhlshare/alive.txt`, 'alive')
  write(root, `${DRIVE}/hyhlshare/download/film`, Buffer.alloc(OTHER_BYTES / 2, 'film'))
  write(root, `${DRIVE}/PVOD/library/VASTads/advert.mp4`, Buffer.alloc(OTHER_BYTES / 2, 'advert'))
  write(root, `${DRIVE}/chrome_config/fetch-user/db`, 'database of Fetch')
  write(root, `${DRIVE}/freetvbox-kept/20261201/recordings/Kept.ts`, 'kept video')
  write(root, `${DATA}/alpine/recordings/Mine.ts`, Buffer.alloc(videoBytes, 'mine'))
  write(root, `${DATA}/alpine/recordings/record7.mpg`, 'mine with a name of Fetch')
  write(root, `${IMPORTED}/It's in - S01E01.ts`, Buffer.alloc(videoBytes, 'imported'))
  write(root, `${PVR}/fetch-originals/record54.mda`, 'details 54')
  write(root, `${PVR}/fetch-originals/record54.nav`, 'places 54')
  write(root, `${ENTRIES}/entry-1`, dvrEntry({comment: 'fetch-import 540623765 record54',
    filename: `/recordings/Imported/It's in - S01E01.ts`.replaceAll('/', '\\/')}))
  write(root, `${ENTRIES}/entry-2`, dvrEntry({comment: 'fetch-import 1 record99',
    filename: '/recordings/Imported/Gone.ts'}))
}

export const quietUi = () => {
  const seen = {progress: [], lines: [], asked: []}
  return {seen, step: (_label, work) => work(), table: (rows) => seen.lines.push(...rows.flat()),
    line: () => {}, info: (text) => seen.lines.push(text), warn: (text) => seen.lines.push(text),
    progress: (event) => seen.progress.push(event), interactive: () => true,
    ask: async (question) => { seen.asked.push(question); return null }}
}
