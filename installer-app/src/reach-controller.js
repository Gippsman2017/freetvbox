import {reachFailure, secondAddressQuestion} from '../../installer/src/reach-words.js'
import {describeFailure} from './advice.js'

export const createReach = ({core, connect, prompt, dropPrompts, emit, platform}) => {
  const state = {isReaching: false, stop: null}

  const hasNearbyBox = async () => ({isNearby: await core.hasUnreachedBox({boxes: []})
    .catch(() => false)})

  const leftoverAddress = async () => ({address: await core.leftoverAddress().catch(() => null)})

  const reach = async ({address, isReachable}) => {
    const host = String(address ?? '').trim()
    if (state.isReaching) return {error: 'already-reaching', host}
    state.isReaching = true
    const stop = createStop()
    state.stop = stop
    try {
      const {host: home, found, isLeftover} = await core.reachBox({host, isSilent: !isReachable,
        listenForStop: () => stop,
        ask: async () => !stop.isStopped() &&
          prompt({kind: 'confirm', ...secondAddressQuestion(platform)}),
        tell: (text) => emit({type: 'connecting', text})})
      if (stop.isStopped()) throw cancelled()
      if (!found) return {error: 'no-answer', host}
      return {...await connect({address: home}), isLeftover}
    } catch (error) {
      return {error: 'not-reached', host, reason: error.code, failure: describeFailure(error)}
    } finally {
      state.isReaching = false
      state.stop = null
    }
  }

  const cancelReach = () => {
    if (state.stop) {
      state.stop.stop()
      dropPrompts()
    }
    return {}
  }

  return {hasNearbyBox, leftoverAddress, reach, cancelReach}
}

const cancelled = () => Object.assign(reachFailure({reason: 'stopped', isCancel: true}),
  {isCancel: true})

const createStop = () => {
  const state = {isStopped: false, reject: () => {}}
  const stopped = new Promise((_resolve, reject) => { state.reject = reject })
  stopped.catch(() => {})
  return {stopped, isStopped: () => state.isStopped, close: () => {}, stop: () => {
    state.isStopped = true
    state.reject(cancelled())
  }}
}
