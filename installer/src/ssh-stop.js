import {SSH_STOPPED} from './ssh-check.js'
import {NOT_REMOVED_ADVICE, REMOVED_MESSAGE, REMOVE_KEEPS_QUESTION, REMOVE_QUESTION,
  RESTARTED_MESSAGE, SSH_MESSAGE, TV_WORKED, keptLines, removedAdvice, sshStopPage}
  from './ssh-words.js'
import {withAdvice} from './ui.js'

export const FREETVBOX_REMOVED = 'freetvbox-removed'
export const NOT_REMOVED = 'freetvbox-not-removed'
export const BOX_RESTARTED = 'box-restarted'
export const ANSWERS = {again: 'again', remove: 'remove', leave: 'leave'}

export const confirmOrAsk = async ({ui, confirm, resume, remove, onStop = async () => {},
  keepsTv = false, tvWorked = false, returnsToFreetvbox = false, canDelete = true}) => {
  let work = confirm
  for (;;) {
    const stop = await work().then(() => null, (error) => sshStopIn(error) ?? Promise.reject(error))
    if (!stop) return
    await onStop(stop)
    const page = sshStopPage({cause: stop.sshCause, tvWorked, returnsToFreetvbox})
    const answer = await askWhatNext({ui, page, canDelete})
    if (answer === ANSWERS.remove) throw await removed(remove)
    if (answer !== ANSWERS.again) throw kept({page, keepsTv, tvWorked, returnsToFreetvbox})
    work = () => resume().then(confirm)
  }
}

export const isDecided = (error) => DECIDED.includes(error?.code)

export const noReplyStop = (cause) => Object.assign(new Error('The box did not answer.', {cause}),
  {code: SSH_STOPPED, sshCause: 'no-reply', sshLines: []})

export const boxRestarted = () => settled({code: BOX_RESTARTED, message: RESTARTED_MESSAGE,
  advice: 'The box can have a new IP address. Run "freetvbox find" to see it, then run install again.'})

const DECIDED = [SSH_STOPPED, FREETVBOX_REMOVED, NOT_REMOVED, BOX_RESTARTED]

const sshStopIn = (error) => [error, error?.cause].find((each) => each?.sshCause) ?? null

const askWhatNext = async ({ui, page, canDelete}) => {
  for (;;) {
    const answer = await ui.chooseAfterStop?.(page) ?? ANSWERS.leave
    if (answer !== ANSWERS.remove) return answer
    if (await ui.confirm(canDelete ? REMOVE_QUESTION : REMOVE_KEEPS_QUESTION)) return answer
  }
}

const removed = async (remove) => {
  const done = await remove().catch(() => null)
  return done
    ? settled({code: FREETVBOX_REMOVED, message: REMOVED_MESSAGE, advice: removedAdvice(done)})
    : settled({code: NOT_REMOVED, message: 'Freetvbox couldn\'t be removed.',
      advice: NOT_REMOVED_ADVICE})
}

const kept = ({page, keepsTv, tvWorked, returnsToFreetvbox}) => Object.assign(settled({code: SSH_STOPPED,
  message: [SSH_MESSAGE, tvWorked && TV_WORKED].filter(Boolean).join(' '),
  advice: [page.cause, ...keptLines({returnsToFreetvbox}), 'To finish it now, run install again.'].join(' ')}),
{keepsTv})

const settled = ({code, message, advice}) =>
  withAdvice(Object.assign(new Error(message), {code}), advice)
