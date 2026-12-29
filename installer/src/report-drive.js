import {randomBytes} from 'node:crypto'
import {INSTALL_DIR, MOUNT_POINT} from './box.js'
import {markCommand} from './drive-setup.js'
import {DRIVE_FUNCTIONS} from './fetch-drive.js'

export const READABLE = ['mounted', 'opened read-only']

export const withReportDrive = async ({shell, close = shell, work,
  folder = `/tmp/freetvbox-report-${randomBytes(4).toString('hex')}`}) => {
  const {output} = await shell.run(openDriveCommand(folder)).catch(() => ({output: ''}))
  const drive = STATES[/DRIVE_[A-Z]+/.exec(output)?.[0]] ?? 'could not be mounted'
  const isOurs = drive === 'opened read-only'
  try {
    return await work({drive, shell: isOurs ? shellAt({shell, folder}) : shell})
  } finally {
    if (!UNTOUCHED.includes(drive)) {
      await close.run(closeDriveCommand(folder), {timeoutMs: CLOSE_MS}).catch(() => {})
    }
  }
}

export const openDriveCommand = (folder) => `${DRIVE_FUNCTIONS}` +
  `if grep -q ' ${MOUNT_POINT} ' /proc/mounts; then echo DRIVE_MOUNTED; ` +
  "elif grep -q '^/dev/sda' /proc/mounts; then echo DRIVE_BUSY; " +
  'elif grep -q LD_PRELOAD= /proc/cmdline && ' +
  `! grep -q 'disk screen stays$' ${INSTALL_DIR}/boot.log 2>/dev/null; then echo DRIVE_WAITING; ` +
  `elif ! internal_disk || [ -n "$(${markCommand()})" ]; then echo DRIVE_UNKNOWN; ` +
  'elif disk=$(fetch_disk) && [ "$(dd if=$disk bs=4 count=1 2>/dev/null)" = XFSB ]; then ' +
  `mkdir ${folder} && mount -t xfs -o ro,norecovery $disk ${folder} && echo DRIVE_OPENED && ` +
  `{ (trap '' HUP; sleep ${LATEST_CLOSE_SECONDS}; ${closeDriveCommand(folder)}) ` +
  '< /dev/null > /dev/null 2>&1 & }; ' +
  'else echo DRIVE_UNKNOWN; fi'

export const closeDriveCommand = (folder) => `if grep -q ' ${folder} ' /proc/mounts; then ` +
  `umount ${folder} || umount -l ${folder}; fi; rmdir ${folder} 2>/dev/null; true`

const STATES = {
  DRIVE_MOUNTED: 'mounted',
  DRIVE_OPENED: 'opened read-only',
  DRIVE_BUSY: 'mounted in another place',
  DRIVE_WAITING: 'not mounted by the start-up of Freetvbox yet',
  DRIVE_UNKNOWN: 'missing, not finished or unknown',
}
const UNTOUCHED = ['mounted', STATES.DRIVE_BUSY, STATES.DRIVE_WAITING, STATES.DRIVE_UNKNOWN]
const CLOSE_MS = 15000
const LATEST_CLOSE_SECONDS = 240

const shellAt = ({shell, folder}) => Object.assign(Object.create(shell), {
  run: (command, options) => shell.run(command.replaceAll(MOUNT_POINT, folder), options)})
