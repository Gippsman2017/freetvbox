import crypto from 'node:crypto'
import net from 'node:net'
import os from 'node:os'
import {probeHost} from './discover.js'
import {giveHomeAddress} from './home-address.js'
import {addSecondAddress} from './reach-helper.js'
import {createNote} from './reach-note.js'
import {openShell} from './telnet.js'
import {boxMacsNear, ipv4Of, networkCards, sharesNetwork, sharesSmallNetwork}
  from './reach-network.js'
import {addressFromLastTime, CONNECTING, MOVING, NEARBY_BOX, plainWords, reachFailure,
  secondAddressQuestion, stayedAddress, USING_LAST_ADDRESS} from './reach-words.js'

export const reachBox = async ({host, ask, tell = () => {}, inWindow = false, isSilent = false,
  ...pretend}) => {
  const system = {...realSystem, ...pretend}
  const isServiceMode = SERVICE_MODE_ADDRESS.test(host)
  const looking = isServiceMode ? settled(lookForBox(system)) : null
  const old = isServiceMode ? await system.note.current() : null
  const isOldBeside = Boolean(old) && sameFirstThree(old.address, host)
  if (isOldBeside && old.isBusy) throw reachFailure({reason: 'busy'})
  const direct = isSilent ? null : await system.probe({host, timeoutMs: PROBE_MS})
  if ((direct && !isOldBeside) || !isServiceMode) return {host, found: direct}
  const {cards, card, isSeen} = (await looking).value ?? NO_CARDS
  const interfaces = withoutAddress({interfaces: system.interfaces(), address: old?.address})
  if (isOldBeside) return moveWithOld({host, isSeen, cards, interfaces, tell, system})
  const plan = secondAddressPlan({host, cards, interfaces, pick: system.pick})
  if (plan.isInside) return {host, found: null}
  if (plan.overlaps) throw reachFailure({reason: 'overlaps', host})
  if (!card) throw reachFailure({reason: 'not-here'})
  if (!await ask()) throw reachFailure({reason: 'cancelled'})
  const stop = system.listenForStop()
  try {
    return await reachWithSecond({host, plan, card, isSeen, cards, interfaces, inWindow, tell,
      stop, old: old?.isBusy ? null : old, system})
  } finally {
    stop.close()
  }
}

const reachWithSecond = async ({host, plan, card, isSeen, cards, interfaces, inWindow, tell, stop,
  old, system}) => {
  await system.note.write({card: card.id, address: plan.address})
  const second = await system.addAddress({card: card.id, address: plan.address, host, inWindow,
    old, stopped: stop.stopped}).catch(async (error) => {
      if (!await system.note.current()) await system.note.keep(old)
      throw stop.isStopped() ? reachFailure({reason: 'cancelled'}) : error
    })
  const isHome = (address) => isOnCardNetwork({address, cards, interfaces})
  const moving = new AbortController()
  const move = await settled(within({ms: MOVE_MS, stopped: stop.stopped,
    work: moveHome({host, isSeen, isHome, tell, system, signal: moving.signal})}))
  moving.abort()
  const isLeftover = !await second.release()
  if (!isLeftover) await system.note.forget()
  if (!isLeftover) await system.note.keep(old)
  if (move.error?.code === 'stopped' && !isLeftover) {
    throw reachFailure({reason: 'stopped', isUndone: true, isCancel: move.error.isCancel})
  }
  if (move.error) throw withLeftover({error: explained({error: move.error, host}), isLeftover})
  return {...move.value, isLeftover}
}

const moveWithOld = async ({host, isSeen, cards, interfaces, tell, system}) => {
  tell(USING_LAST_ADDRESS)
  const stop = system.listenForStop()
  const isHome = (address) => isOnCardNetwork({address, cards, interfaces})
  const moving = new AbortController()
  const move = await settled(within({ms: MOVE_MS, stopped: stop.stopped,
    work: moveHome({host, isSeen, isHome, tell, system, signal: moving.signal})}))
  moving.abort()
  stop.close()
  if (move.error) throw explained({error: move.error, host})
  return {...move.value, isLeftover: false}
}

export const reachFromTerminal = async ({host, ui, ...pretend}) => {
  if (!host) return host
  await tellLeftover({ui, ...pretend})
  const ask = () => {
    const {title, detail} = secondAddressQuestion(process.platform)
    ui.title(title)
    linesOf(detail).forEach((line) => ui.info(line))
    return saysYes(ui)
  }
  try {
    const reached = await reachBox({host, ask, tell: (text) => ui.info(text),
      listenForStop: stopOnCtrlC, ...pretend})
    if (reached.isLeftover) ui.warn(lineOf(stayedAddress(process.platform)))
    if (reached.host !== host) ui.info(`The box is now at ${reached.host} on your home network.`)
    return reached.host
  } catch (error) {
    if (error.advice) error.advice = plainWords(error.advice)
    error.message = plainWords(error.message)
    throw error
  }
}

const tellLeftover = async ({ui, note = realSystem.note}) => {
  const address = await note.leftover()
  if (!address) return
  ui.info(lineOf(addressFromLastTime({address, platform: process.platform})))
}

const linesOf = (text, width = 74) => text.split(' ').reduce((lines, word) => {
  const longer = `${lines.at(-1)} ${word}`.trim()
  return longer.length > width ? [...lines, word] : [...lines.slice(0, -1), longer]
}, [''])

const lineOf = ({message, advice}) => plainWords(`${message} ${advice}`)

const saysYes = async (ui) => {
  if (!ui.interactive()) return ui.confirm('Continue?')
  const answer = await ui.ask('Continue? (Y/n) ').catch((error) => {
    if (error.code === 'no-answer') return 'no'
    throw error
  })
  return /^(y(es)?)?$/i.test(answer ?? 'no')
}

const stopOnCtrlC = () => {
  const state = {isStopped: false}
  let onStop
  const stopped = new Promise((_resolve, reject) => {
    onStop = () => {
      state.isStopped = true
      reject(reachFailure({reason: 'stopped'}))
    }
  })
  stopped.catch(() => {})
  process.on('SIGINT', onStop)
  return {stopped, isStopped: () => state.isStopped,
    close: () => process.off('SIGINT', onStop)}
}

const neverStops = () => ({stopped: new Promise(() => {}), isStopped: () => false, close: () => {}})

export const hasUnreachedBox = async ({boxes, cards = networkCards, macsNear = nearCard}) => {
  if (boxes.some(({kind}) => kind === 'service-mode')) return false
  const known = new Set(boxes.map(({mac}) => mac?.toLowerCase()).filter(Boolean))
  const near = await Promise.all((await cards()).map((card) => macsNear(card)))
  return near.flat().some((mac) => !known.has(mac))
}

export const nearbyBoxLine = `${NEARBY_BOX.message} ${NEARBY_BOX.advice}`

export const secondAddressPlan = ({host, cards, interfaces, pick = crypto.randomInt}) => {
  const names = new Set(cards.map(({name}) => name))
  const entries = Object.entries(interfaces)
    .flatMap(([name, list]) => ipv4Of(list).map((entry) => ({...entry, name})))
  if (entries.some((entry) => names.has(entry.name) && sharesNetwork({host, entry}))) {
    return {isInside: true}
  }
  const last = Number(host.split('.')[3])
  const overlaps = [0, 255].includes(last) ||
    entries.some((entry) => sharesSmallNetwork({host, entry}))
  return overlaps ? {overlaps} : {address: addressBeside({host, pick})}
}

const isOnCardNetwork = ({address, cards, interfaces}) => net.isIPv4(address) &&
  cards.flatMap(({name}) => ipv4Of(interfaces[name]))
    .some((entry) => entry.address !== address && sharesNetwork({host: address, entry}))

export const addressBeside = ({host, pick}) => {
  const boxNumber = Number(host.split('.')[3])
  const number = 2 + pick(251)
  return `${firstThree(host)}.${number < boxNumber ? number : number + 1}`
}

const firstThree = (address) => address.slice(0, address.lastIndexOf('.'))

const sameFirstThree = (left, right) => firstThree(left) === firstThree(right)

const withoutAddress = ({interfaces, address}) => Object.fromEntries(Object.entries(interfaces)
  .map(([name, list]) => [name, (list ?? []).filter((entry) => entry.address !== address)]))

const PROBE_MS = 3000
const ANSWER_MS = 20000
const MOVE_MS = 100000
const SERVICE_MODE_ADDRESS = /^10(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/

const nearCard = (card) => boxMacsNear({card}).catch(() => [])

const realSystem = {
  probe: probeHost,
  cards: networkCards,
  interfaces: () => os.networkInterfaces(),
  macsNear: nearCard,
  addAddress: addSecondAddress,
  giveAddress: ({host, signal}) => giveHomeAddress({host, connect: openShell, signal}),
  listenForStop: neverStops,
  pick: crypto.randomInt,
  note: createNote(),
  answerMs: ANSWER_MS,
}

const NO_CARDS = {cards: [], card: null, isSeen: false}

const lookForBox = async (system) => {
  const cards = await system.cards()
  const {card, isSeen} = await cardOfBox({cards, macsNear: system.macsNear})
  return {cards, card, isSeen}
}

const cardOfBox = async ({cards, macsNear}) => {
  const seen = await Promise.all(cards.map(async (card) => (await macsNear(card)).length > 0))
  const index = seen.indexOf(true)
  return {card: cards[Math.max(index, 0)], isSeen: index >= 0}
}

const moveHome = async ({host, isSeen, isHome, tell, system, signal}) => {
  tell(CONNECTING)
  if (!await answerFrom({host, system, signal})) {
    throw reachFailure({reason: isSeen ? 'no-reply' : 'not-here', host})
  }
  tell(MOVING)
  const home = await system.giveAddress({host, signal})
  if (!isHome(home)) throw reachFailure({reason: 'other-network'})
  const found = await answerFrom({host: home, system, signal})
  if (!found) throw reachFailure({reason: 'other-network'})
  return {host: home, found}
}

const answerFrom = async ({host, system, signal}) => {
  const deadline = Date.now() + system.answerMs
  for (;;) {
    const found = await system.probe({host, timeoutMs: PROBE_MS})
    if (found || signal.aborted || Date.now() >= deadline) return found
    await new Promise((resolve) => setTimeout(resolve, 500))
  }
}

const within = ({ms, work, stopped}) => {
  let timer
  const late = new Promise((_resolve, reject) => {
    timer = setTimeout(() => reject(reachFailure({reason: 'too-slow'})), ms)
  })
  work.catch(() => {})
  return Promise.race([work, late, stopped]).finally(() => clearTimeout(timer))
}

const settled = (work) => work.then((value) => ({value}), (error) => ({error}))

const explained = ({error, host}) => {
  if (error.advice) return error
  const reason = error.code === 'auth' ? 'asks-password' : 'too-slow'
  return Object.assign(reachFailure({reason, host}), {cause: error})
}

const withLeftover = ({error, isLeftover}) => isLeftover
  ? Object.assign(error, {advice: `${error.advice} ${stayedAddress(process.platform).message} ` +
    stayedAddress(process.platform).advice}) : error
