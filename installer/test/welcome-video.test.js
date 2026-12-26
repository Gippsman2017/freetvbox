import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import {installWelcomeVideo, placeVideoCommand, WELCOME_VIDEO_FLAG, WELCOME_VIDEO_TAG}
  from '../src/welcome-video.js'

const video = Buffer.from('welcome video bytes')
const sha256 = crypto.createHash('sha256').update(video).digest('hex')

const sshOf = ({uploadFails = false, placeCode = 0} = {}) => {
  const commands = []
  const uploads = []
  return {
    commands,
    uploads,
    run: async (command) => {
      commands.push(command)
      return {code: command.includes('sha256sum -c') ? placeCode : 0, output: ''}
    },
    upload: async (options) => {
      if (uploadFails) throw new Error('damaged')
      uploads.push(options)
    },
  }
}

test('the video goes over SSH, is checked, and then the play-once flag is written', async () => {
  const ssh = sshOf()
  assert.deepEqual(await installWelcomeVideo({video, openSsh: async () => ssh}),
    {copied: WELCOME_VIDEO_TAG})
  assert.equal(ssh.uploads[0].path, '/tmp/sda1/freetvbox/alpine/var/cache/freetvbox-welcome/welcome.ts')
  assert.deepEqual(ssh.uploads[0].data, video)
  const place = ssh.commands.findIndex((command) => command.includes('sha256sum -c'))
  assert.ok(ssh.commands[place].includes(`${sha256}  /var/cache/freetvbox-welcome/welcome.ts`))
  assert.ok(ssh.commands[place].includes(`welcome-video-2 ${sha256} ${video.length}`))
  assert.equal(ssh.commands.at(-1), `date +%s > ${WELCOME_VIDEO_FLAG} && sync`)
  assert.ok(place < ssh.commands.length - 1)
})

test('no video, no SSH, a damaged upload or a failed hash check writes no flag', async () => {
  const cases = [
    {options: {video: undefined, openSsh: async () => sshOf()}, skipped: 'not-in-installer'},
    {options: {video, openSsh: async () => { throw new Error('no ssh') }}, skipped: 'no-ssh'},
    {options: {video, openSsh: undefined}, skipped: 'no-ssh'},
    {options: {video, openSsh: async () => sshOf({uploadFails: true})}, skipped: 'copy-failed'},
    {options: {video, openSsh: async () => sshOf({placeCode: 1})}, skipped: 'copy-failed'},
  ]
  for (const {options, skipped} of cases) {
    assert.deepEqual(await installWelcomeVideo(options), {skipped})
  }
})

test('the hash is checked and the tag written before the video moves into place', () => {
  const command = placeVideoCommand({tag: WELCOME_VIDEO_TAG,
    file: {name: 'welcome.ts', sha256, bytes: video.length}})
  assert.ok(command.indexOf('sha256sum -c') < command.indexOf('mv /tmp/sda1'))
  assert.ok(command.indexOf('video.tag') < command.indexOf('mv /tmp/sda1'))
})
