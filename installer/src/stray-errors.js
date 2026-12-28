import {describeError, withoutSecrets} from './safe-text.js'

export const catchStrayErrors = ({log, onError, processEvents = process}) =>
  processEvents.on('uncaughtException', (error, origin) => {
    log(`Error (${origin}): ${describeError(error)}`)
    if (isClosedReplyError(error)) return log(HARMLESS)
    log(`What happened: ${strayWords(error)}`)
    onError(error instanceof Error ? error : new Error(String(error)))
  })

export const isClosedReplyError = (error) => error?.code === 'ERR_ASSERTION' &&
  CLOSED_REPLY_FRAME.test(error.stack)

export const strayWords = (error) => withoutSecrets(error?.message || error)

const CLOSED_REPLY_FRAME = /^\s+at Parser\.finish \(node:internal\/deps\/undici\//m
const HARMLESS = 'That error is harmless: a connection closed before its reply was read. The work goes on.'
