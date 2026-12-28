import * as box from './box.js'
import {FETCH_RUNLEVEL, returnProblem, settingsChanged} from './fetch-return.js'
import {connectToBox} from './install.js'
import {anotherBox, sameMac} from './same-box.js'
import {withAdvice} from './ui.js'

export const NOT_CONFIRMED = 'The installer couldn\'t confirm that the box will start the Fetch software.'

export const STOPPED_PART_WAY = 'Switch the box off and on at the wall. If the TV then shows the ' +
  'Service Mode screen, try again.'

export const goBackToFetch = async ({host, mac, ui, connect = connectToBox}) => {
  const shell = await connect({host, ui})
  try {
    return await restartIntoFetch({shell, mac})
  } finally {
    shell.close?.()
  }
}

export const restartIntoFetch = async ({shell, mac}) => {
  const found = await box.describeBox(shell)
  if (!sameMac(found.mac, mac)) throw anotherBox()
  const problem = await returnProblem({shell, found})
  if (problem) throw problem
  await startFetchNext({shell}).catch((error) => { throw notConfirmed(error) })
  await shell.run('sync; setsid sh -c "sleep 2; reboot" < /dev/null > /dev/null 2>&1 &')
    .catch(() => {})
  return {isRestarting: true}
}

export const notConfirmed = ({message, advice = STOPPED_PART_WAY, code}) => withAdvice(
  Object.assign(new Error(NOT_CONFIRMED), {code, boxDetails: [`Back to Fetch: ${message}`]}), advice)

const startFetchNext = async ({shell}) => {
  const {copies: before} = await box.readEnvironment(shell)
  if (before.every(({RUNLEVEL}) => RUNLEVEL === FETCH_RUNLEVEL)) return
  const failure = await box.writeEnvironmentValue({shell, name: 'RUNLEVEL', value: FETCH_RUNLEVEL})
    .then(() => null, (error) => error)
  const {copies: after} = await box.readEnvironment(shell).catch((error) => { throw failure ?? error })
  if (!box.sameApartFrom({copies: [...before, ...after], names: ['RUNLEVEL']})) throw settingsChanged()
  if (failure) throw failure
}
