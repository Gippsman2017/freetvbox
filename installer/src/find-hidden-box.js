import {FACTORY_SERVER, FIXED_ADDRESS} from './reach-helper.js'
import {coversAllOfTen, ipv4Of, isBoxMac, neighboursIn, sharesNetwork} from './reach-network.js'
import {isOnCardNetwork, lookForBox, moveToHome, NO_CARDS, PROBE_MS, realSystem, settled,
  withPresentAddress, withSecondAddress} from './reach-steps.js'
import {askInTerminal, inPlainWords, runLogged, stopOnCtrlC, tellLeftover, warnStayed}
  from './reach-terminal.js'
import {withTrace} from './reach-trace.js'
import {asHidden, boxName, findQuestion, LOOKING, MOVING, reachFailure, USING_LAST_ADDRESS}
  from './reach-words.js'

export const findHiddenBoxes = ({ask, tell = () => {}, inWindow = false, trace, ...pretend}) =>
  withTrace({trace, system: {...realSystem, ...pretend},
    work: (system) => findWith({system, ask, tell, inWindow})})

const findWith = async ({system, ask, tell, inWindow}) => {
  const old = await system.note.current()
  if (old?.isBusy) throw hiddenFailure('busy')
  const {cards, card, isSeen, macs} = (await settled(lookForBox(system))).value ?? NO_CARDS
  if (!card) throw hiddenFailure('hidden-not-here')
  const isPresent = addressesOf(system.interfaces()).includes(FACTORY_SERVER)
  const interfaces = withoutWideAddress(system.interfaces())
  const isHome = (address) => isOnCardNetwork({address, cards, interfaces})
  const search = {system, isHome, isSeen, macs, tell}
  const explain = explainedHidden
  if (!isPresent) {
    await requireFreeWay({cards, interfaces, system})
    if (!await ask()) throw hiddenFailure('cancelled')
  }
  if (isPresent && old?.address === FACTORY_SERVER) tell(USING_LAST_ADDRESS)
  const stop = system.listenForStop()
  try {
    if (isPresent) {
      return await withPresentAddress({stop, explain,
        work: (signal) => meetBoxes({...search, signal})})
    }
    return await withSecondAddress({address: FACTORY_SERVER, card, inWindow, old, stop, system,
      explain, work: async (signal) => {
        await requireOwnWay({system, cards, interfaces, signal})
        return meetBoxes({...search, signal})
      }})
  } catch (error) {
    throw explainedHidden(error)
  } finally {
    stop.close()
  }
}

export const findHiddenFromTerminal = async ({ui, ...pretend}) => {
  await tellLeftover({ui, note: pretend.note ?? realSystem.note})
  const ask = () => askInTerminal({ui, question: findQuestion(process.platform)})
  try {
    const {boxes, isLeftover} = await runLogged({ui, name: 'search', work: (trace) =>
      findHiddenBoxes({ask, tell: (text) => ui.info(text), listenForStop: stopOnCtrlC, trace,
        ...pretend})})
    if (isLeftover) warnStayed(ui)
    boxes.forEach(({host, mac}) => ui.info(`${boxes.length > 1 ? boxName(mac) : 'The box'} is ` +
      `now at ${host} on your home network.`))
    return boxes
  } catch (error) {
    throw inPlainWords(error)
  }
}

const FAR_SERVICE_ADDRESS = '10.204.236.90'
const INTERNET_ADDRESS = '203.0.113.1'
const OWN_WAY_MS = 6000
const FINAL_FAILURES = new Set(['no-lease', 'not-moved', 'other-network', 'auth'])

const requireFreeWay = async ({cards, interfaces, system}) => {
  const entries = cards.flatMap(({name}) => ipv4Of(interfaces[name]))
  if (entries.some(coversAllOfTen)) throw hiddenFailure('wide-network')
  const [service, internet] = await Promise.all([FAR_SERVICE_ADDRESS, INTERNET_ADDRESS]
    .map((host) => system.sourceFor(host)))
  const isOwnCard = entries.some(({address}) => address === service)
  if (service && service !== internet && !isOwnCard) throw hiddenFailure('vpn')
  const isNearHome = entries.some((entry) => sharesNetwork({host: FACTORY_SERVER, entry}))
  if (isNearHome && await system.isUsed({host: FACTORY_SERVER})) {
    throw hiddenFailure('address-in-use')
  }
}

const requireOwnWay = async ({system, cards, interfaces, signal}) => {
  const deadline = Date.now() + Math.min(OWN_WAY_MS, system.listenMs)
  for (;;) {
    const source = await system.sourceFor(FAR_SERVICE_ADDRESS)
    if (!source || source === FACTORY_SERVER || signal.aborted) return
    if (Date.now() >= deadline) {
      const isOwnCard = cards.flatMap(({name}) => ipv4Of(interfaces[name]))
        .some(({address}) => address === source)
      throw hiddenFailure(isOwnCard ? 'unavailable' : 'vpn')
    }
    await pause(system.pauseMs)
  }
}

const meetBoxes = async (search) => {
  const heard = new Set()
  const portmap = search.system.callPortmap({from: FACTORY_SERVER, onReply: (host) => {
    if (host.startsWith('10.') && !search.isHome(host)) heard.add(host)
  }})
  try {
    return await listenForBoxes({...search, heard})
  } finally {
    portmap.close()
  }
}

const listenForBoxes = async ({system, isHome, isSeen, macs, tell, signal, heard}) => {
  tell(LOOKING)
  const deadline = Date.now() + system.listenMs
  const state = {found: new Map(), failed: new Map(), settleAt: Infinity, isLastTry: false}
  const meet = (neighbour) => meetBox({...neighbour, state, system, isHome, tell, signal})
  while (!signal.aborted) {
    await fillTable({system, heard})
    const neighbours = await hiddenNeighbours({system, isHome, state})
    await Promise.all(neighbours.map(meet))
    const settledCount = state.found.size + state.failed.size
    if (settledCount && state.settleAt === Infinity) state.settleAt = Date.now() + system.settleMs
    const hasMetAll = settledCount > 0 && macs.length > 0 && settledCount >= macs.length
    if (hasMetAll || Date.now() >= state.settleAt || state.isLastTry) break
    if (Date.now() >= deadline) {
      state.isLastTry = true
      if (!isHome(FIXED_ADDRESS)) await system.probe({host: FIXED_ADDRESS, timeoutMs: PROBE_MS})
    } else {
      await pause(system.pauseMs)
    }
  }
  if (state.found.size) return {boxes: [...state.found.values()]}
  throw [...state.failed.values()][0] ??
    hiddenFailure(isSeen ? 'hidden-no-reply' : 'hidden-not-here')
}

const fillTable = async ({system, heard}) => {
  if (!heard.size) return
  const hosts = [...heard]
  heard.clear()
  const listed = neighboursIn(await system.readNeighbours().catch(() => ''))
  await Promise.all(hosts.filter((host) => !listed.some((entry) => entry.host === host))
    .map((host) => system.probe({host, timeoutMs: PROBE_MS})))
}

const hiddenNeighbours = async ({system, isHome, state}) =>
  neighboursIn(await system.readNeighbours().catch(() => ''))
    .filter(({host, mac}) => host.startsWith('10.') && isBoxMac(mac) && !isHome(host) &&
      !state.found.has(mac) && !state.failed.has(mac))

const meetBox = async ({host, mac, state, system, isHome, tell, signal}) => {
  const answer = await system.probe({host, timeoutMs: PROBE_MS})
  if (answer?.kind !== 'service-mode' || signal.aborted) return
  tell(MOVING)
  try {
    const home = await moveToHome({host, isHome, system, signal})
    state.found.set(mac, {...home.found, host: home.host, mac})
  } catch (error) {
    if (FINAL_FAILURES.has(error.code)) state.failed.set(mac, Object.assign(error, {host}))
    else tell(LOOKING)
  }
}

const withoutWideAddress = (interfaces) => Object.fromEntries(Object.entries(interfaces)
  .map(([name, list]) => [name, (list ?? [])
    .filter((entry) => !(entry.address === FACTORY_SERVER && coversAllOfTen(entry)))]))

const addressesOf = (interfaces) => Object.values(interfaces).flat()
  .map((entry) => entry?.address)

const hiddenFailure = (reason) => reachFailure({reason, isHidden: true})

const explainedHidden = (error) => {
  if (error.isHidden || error.code === 'stopped') return error
  if (error.advice) return asHidden(error)
  const reason = error.code === 'auth' ? 'asks-password' : 'too-slow'
  return Object.assign(reachFailure({reason, isHidden: true, host: error.host}), {cause: error})
}

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
