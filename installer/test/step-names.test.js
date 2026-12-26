import {test} from 'node:test'
import assert from 'node:assert/strict'
import {withStepNames} from '../src/step-names.js'

const makeUi = () => {
  const said = []
  const say = (text = '') => said.push(text)
  const clock = {ms: 0}
  const ui = withStepNames({now: () => clock.ms, ui: {line: say, title: say, info: say, warn: say,
    table: (rows) => rows.forEach((row) => said.push(row.join(': '))),
    confirm: async (question) => { said.push(`? ${question}`); return true },
    step: async (label, action) => { said.push(`step ${label}`); return action() }}})
  return {ui, said, clock}
}

test('the command shows the step names of the app, with no technical line between them', async () => {
  const {ui, said, clock} = makeUi()
  await ui.step('Connect to the box at 192.0.2.40', async () => null)
  await ui.step('Check the box', async () => ui.info('Reading the hard drive'))
  ui.title('Found a Fetch box')
  await ui.confirm('Install Freetvbox on this box?')
  await ui.step('Save the box details and logins on this computer', async () => null)
  await ui.step('Copy Freetvbox to the box', async () => { clock.ms += 30000 })
  await ui.step('Restart the box', async () => ui.info('tuning 226.500 MHz (8/32), signal on 2 so far'))
  await ui.step('Build Alpine Linux on the box (downloads about 58 MB)', async () => {
    clock.ms += 180000
    ui.warn('The start-up picture was not changed.')
  })
  ui.finish()
  assert.deepEqual(said, ['… Check the box', 'Reading the hard drive', '✓ Check the box',
    'Found a Fetch box', '? Install Freetvbox on this box?', '… Copy Freetvbox to the box',
    '✓ Copy Freetvbox to the box (30 s)', '… Restart the box', '✓ Restart the box',
    '… Set up the recorder', 'The start-up picture was not changed.', '✓ Set up the recorder (3 min)'])
})

test('a failure names the step of the app and keeps the cause and the advice', async () => {
  const {ui, said} = makeUi()
  const cause = Object.assign(new Error('No TV signal on any frequency.'), {advice: 'Check it.'})
  await assert.rejects(ui.step('Find TV channels on each frequency (takes a few minutes)',
    async () => { throw cause }), (error) => error.message === 'Find TV channels: No TV signal on ' +
      'any frequency.' && error.cause === cause && error.advice === 'Check it.')
  assert.equal(said.at(-1), '✗ Find TV channels')
})
