import {test} from 'node:test'
import assert from 'node:assert/strict'
import {holdTvDuring, createTvHold, INSTALL_HOLD_FILE} from '../src/install-hold.js'

const recordingShell = ({fails = false} = {}) => {
  const commands = []
  return {commands, run: async (command) => {
    commands.push(command)
    if (fails) throw new Error('The box closed the telnet session.')
    return {code: 0, output: ''}
  }}
}

const recordingCalls = () => {
  const calls = []
  return {calls, call: async ({host, action}) => calls.push(`${host} ${action}`)}
}

const writesFlag = (shell) => shell.commands.some((command) =>
  command.includes(`> ${INSTALL_HOLD_FILE}`))
const removesFlag = (shell) => shell.commands.some((command) =>
  command.includes(`rm -f ${INSTALL_HOLD_FILE}`))
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

test('the install writes the flag and removes it when the install is done', async () => {
  const shell = recordingShell()
  const {calls, call} = recordingCalls()
  const result = await holdTvDuring({shell, call, beatMs: 5, work: async (tvHold) => {
    await tvHold.hold()
    assert.equal(writesFlag(shell), true)
    assert.equal(removesFlag(shell), false)
    tvHold.beatAt('192.168.1.51')
    return 'done'
  }})
  assert.equal(result, 'done')
  assert.equal(removesFlag(shell), true)
  assert.equal(calls.at(-1), '192.168.1.51 done')
})

test('a failed install tells the TV that the install stopped', async () => {
  const shell = recordingShell()
  const {calls, call} = recordingCalls()
  await assert.rejects(holdTvDuring({shell, call, work: async (tvHold) => {
    await tvHold.hold()
    tvHold.beatAt('192.168.1.51')
    throw new Error('No TV signal on any frequency.')
  }}), /No TV signal/)
  assert.equal(removesFlag(shell), false)
  assert.match(shell.commands.at(-1), /^\[ ! -f \S+installing \] \|\| echo stopped > \S+installing; sync$/)
  assert.equal(calls.at(-1), '192.168.1.51 stopped')
})

test('a failure before the restart removes the flag through the shell alone', async () => {
  const shell = recordingShell()
  const {calls, call} = recordingCalls()
  await assert.rejects(holdTvDuring({shell, call, work: async (tvHold) => {
    await tvHold.hold()
    throw new Error('The new boot.sh does not parse on the box.')
  }}))
  assert.equal(removesFlag(shell), true)
  assert.deepEqual(calls, [])
})

test('the flag is removed through the newest shell after a reconnect', async () => {
  const first = recordingShell()
  const session = recordingShell()
  const {call} = recordingCalls()
  await assert.rejects(holdTvDuring({shell: first, call, work: async (tvHold) => {
    await tvHold.hold()
    tvHold.useShell(session)
    throw new Error('Building Alpine failed')
  }}))
  assert.equal(removesFlag(first), false)
  assert.equal(removesFlag(session), true)
})

test('a closed shell does not hide the install error', async () => {
  const shell = recordingShell({fails: true})
  const {call} = recordingCalls()
  await assert.rejects(holdTvDuring({shell, call, work: async () => {
    throw new Error('The box did not come back within 6 minutes.')
  }}), /did not come back/)
})

test('beats go to the box until the hold is released', async () => {
  const {calls, call} = recordingCalls()
  const tvHold = createTvHold({shell: recordingShell(), call, beatMs: 5})
  tvHold.beatAt('192.168.1.51')
  await wait(30)
  tvHold.beatAt('192.168.1.60')
  await wait(30)
  await tvHold.release()
  const settled = calls.length
  await wait(30)
  assert.equal(calls.length, settled)
  assert.ok(calls.filter((entry) => entry === '192.168.1.51 beat').length >= 2)
  assert.ok(calls.includes('192.168.1.60 beat'))
  assert.equal(calls.at(-1), '192.168.1.60 done')
})
