import crypto from 'node:crypto'
import {copyFiles} from './fast-copy.js'

export const WELCOME_VIDEO_TAG = 'welcome-video-2'
export const WELCOME_VIDEO_FILE = 'welcome.ts'
export const WELCOME_VIDEO_FLAG = '/tmp/sda1/freetvbox/welcome-play-once'

const CHROOT = '/tmp/sda1/freetvbox/alpine'
const CHROOT_INCOMING = '/var/cache/freetvbox-welcome'
const CHROOT_VIDEO_DIR = '/var/lib/freetvbox-welcome'

export const installWelcomeVideo = async ({openSsh, video, receiver, ui}) => {
  if (!video) return {skipped: 'not-in-installer'}
  const ssh = openSsh ? await openSsh().catch(() => null) : null
  if (!ssh) return {skipped: 'no-ssh'}
  const copied = await copyWelcomeVideo({ssh, video, receiver, ui})
  if (!copied) return {skipped: 'copy-failed'}
  const {code} = await ssh.run(`date +%s > ${WELCOME_VIDEO_FLAG} && sync`)
  return code === 0 ? {copied: WELCOME_VIDEO_TAG} : {skipped: 'flag-failed'}
}

export const copyWelcomeVideo = async ({ssh, video, receiver, ui}) => {
  const file = {name: WELCOME_VIDEO_FILE, bytes: video.length,
    sha256: crypto.createHash('sha256').update(video).digest('hex')}
  const prepared = await ssh.run(`rm -rf ${CHROOT}${CHROOT_INCOMING} && mkdir -p ${CHROOT}${CHROOT_INCOMING}`)
  if (prepared.code !== 0) return false
  const arrived = await copyFiles({shell: ssh, receiver, ui, files: [{data: video,
    path: `${CHROOT}${CHROOT_INCOMING}/${file.name}`}]})
    .then(() => true, () => false)
  if (!arrived) return false
  const {code} = await ssh.run(placeVideoCommand({tag: WELCOME_VIDEO_TAG, file}))
  return code === 0
}

export const placeVideoCommand = ({tag, file: {name, sha256, bytes}}) => [
  `echo '${sha256}  ${CHROOT_INCOMING}/${name}' | /sbin/chroot ${CHROOT} sha256sum -c -s`,
  `echo '${tag} ${sha256} ${bytes}' > ${CHROOT}${CHROOT_INCOMING}/video.tag`,
  'sync',
  `rm -rf ${CHROOT}${CHROOT_VIDEO_DIR}`,
  `mv ${CHROOT}${CHROOT_INCOMING} ${CHROOT}${CHROOT_VIDEO_DIR}`,
  'sync',
].join(' && ')
