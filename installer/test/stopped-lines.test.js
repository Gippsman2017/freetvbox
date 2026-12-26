import {test} from 'node:test'
import assert from 'node:assert/strict'
import {DRIVE_WAS_EMPTY, bringInStopped, stoppedLineOf} from '../src/stopped-lines.js'
import {problemOf} from '../src/drive-setup.js'
import {StepError} from '../src/ui.js'

test('the command says that nothing is lost only after the set-up of the drive began', () => {
  const stopped = (label, code) => stoppedLineOf(new StepError({label, cause: problemOf({code})}))
  assert.equal(stopped('Set up the hard drive', 'format-failed'), DRIVE_WAS_EMPTY)
  assert.equal(stopped('Write and read a test file on the hard drive', 'test-failed'), DRIVE_WAS_EMPTY)
  assert.equal(stopped('Check again that the hard drive is empty', 'not-empty'), null)
  assert.equal(stoppedLineOf(problemOf({code: 'not-empty'})), null)
})

test('a line that the command knows wins', () => {
  const stoppedLine = bringInStopped('Run this command again')
  assert.equal(stoppedLineOf({stoppedLine, label: 'Set up the hard drive'}), stoppedLine)
})
