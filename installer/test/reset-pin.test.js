import {test} from 'node:test'
import assert from 'node:assert/strict'
import {SETTINGS_LOCK_OFF_COMMAND, turnOffSettingsLock} from '../src/manage.js'

const fakeShell = (output) => {
  const commands = []
  return {commands, run: async (command) => {
    commands.push(command)
    return {code: 0, output}
  }}
}

test('reset-pin asks freetvboxd on the box itself to turn the lock off', async () => {
  const shell = fakeShell('{"on":false,"wait_seconds":0}')
  await turnOffSettingsLock({shell})
  assert.deepEqual(shell.commands, [SETTINGS_LOCK_OFF_COMMAND])
  assert.match(SETTINGS_LOCK_OFF_COMMAND, /-X POST http:\/\/127\.0\.0\.1:9990\/settings-lock\/off$/)
})

test('reset-pin fails when the box does not confirm the lock is off', async () => {
  for (const output of ['', 'curl: (7) Failed to connect', '{"error":"No TV screen on this box"}']) {
    await assert.rejects(turnOffSettingsLock({shell: fakeShell(output)}),
      /The Settings lock is still on\./)
  }
})
