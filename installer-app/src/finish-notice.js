export const finishNotice = ({action, reply}) => {
  const words = WORDS[action]
  if (!words || reply?.cancelled) return null
  const {name, stopped = `The ${name} stopped`, done, doneText} = words
  if (reply.error) return {title: stopped, body: 'Open the installer to see what to do.'}
  const isDone = !reply.result?.outcome || DONE_OUTCOMES.includes(reply.result.outcome)
  return isDone ? {title: done, body: doneText}
    : {title: `The ${name} needs you`, body: 'Open the installer to see what to do.'}
}

const DONE_OUTCOMES = ['fetch', 'service-mode']

const UNINSTALL = {name: 'uninstall', done: 'Freetvbox is uninstalled',
  doneText: 'Open the installer to see what is where.'}

const AS_BEFORE = 'Your recordings, channels and settings are as they were.'

const DRIVE = {name: 'hard drive set-up', done: 'The hard drive is ready',
  doneText: 'Open the installer to go on.'}

const WORDS = {
  update: {name: 'update', done: 'Freetvbox is updated', doneText: AS_BEFORE},
  repair: {name: 'repair', done: 'Freetvbox is repaired', doneText: AS_BEFORE},
  install: {name: 'install', done: 'Freetvbox is ready', doneText: 'Pick up the remote and look at the TV.'},
  uninstall: UNINSTALL,
  finish: UNINSTALL,
  'bring-in': {name: 'transfer', stopped: 'Bringing in your recordings stopped', done: 'Your recordings and settings are in',
    doneText: 'Open the installer to see what came over.'},
  drive: DRIVE,
  'erase-drive': {...DRIVE, done: 'The hard drive is erased and ready'},
}
