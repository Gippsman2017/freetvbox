import os from 'node:os'
import {withoutBody} from './http-reply.js'
import {loadBoxState, saveBoxState} from './state.js'
import {withAdvice} from './ui.js'

export const FREETVBOXD_PORT = 9990
export const CODE_TRIES = 3
export const CONFIRM_SECONDS = 90
export const CODE_QUESTION = 'Type the code from the TV: '
export const CODE_AGAIN_QUESTION = 'That code isn\'t right. Try again: '
export const NO_CODE = 'no-code'

export const pairComputer = async ({host, mac, ui, makeKey, readKey, request = fetch,
  name = os.hostname()}) => {
  const keyFile = await makeKey({mac})
  const key = (await readKey(`${keyFile}.pub`)).toString().trim()
  await call({request, host, path: '/computer-pairing/start', body: {name}})
  ui.info('The TV shows a 6-digit code for 2 minutes. After you type it, press OK on the ' +
    'remote to give this computer full control of the box.')
  for (let attempt = 1; attempt <= CODE_TRIES; attempt++) {
    const code = (await ui.ask(attempt === 1 ? CODE_QUESTION : CODE_AGAIN_QUESTION) || '').replace(/\s/g, '')
    if (!code) {
      throw withAdvice(Object.assign(new Error('No code was typed.'), {code: NO_CODE}), pairingAdvice)
    }
    const answer = await call({request, host, path: '/computer-pairing', body: {code, key, name},
      allowed: [401], seconds: CONFIRM_SECONDS})
    if (answer.status !== 401) {
      await saveBoxState({mac, state: {...(await loadBoxState(mac)), mac}})
      return keyFile
    }
  }
  throw withAdvice(new Error('The code was not right.'), pairingAdvice)
}

const pairingAdvice = 'Run the command again for a new code. Have the TV on and showing ' +
  'Freetvbox.'

const call = async ({request, host, path, body, allowed = [], seconds = 15}) => {
  const response = await request(`http://${host}:${FREETVBOXD_PORT}${path}`, {method: 'POST',
    headers: {'content-type': 'application/json'}, body: JSON.stringify(body),
    signal: AbortSignal.timeout(seconds * 1000)})
  if (response.ok || allowed.includes(response.status)) return withoutBody(response)
  const {error} = await response.json().catch(() => ({}))
  throw withAdvice(new Error(error || `Pairing failed (HTTP ${response.status}).`),
    pairingAdvice)
}
