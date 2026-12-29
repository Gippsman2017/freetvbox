export const SSH_TITLE = 'The install isn\'t finished'

export const SSH_MESSAGE = 'Freetvbox started on this box, but this computer couldn\'t connect to it ' +
  'over SSH (port 22), so the install isn\'t finished.'

export const TV_WORKED = 'TV and recording worked.'

export const SSH_CAUSES = {
  blocked: 'SSH works on the box, but the connection from this computer doesn\'t get through. ' +
    'Security software, a firewall or a VPN on this computer can block port 22. Allow port 22, or ' +
    'turn that software off for a few minutes. Then try again.',
  'no-banner': 'The box accepts the connection on port 22, but its SSH reply doesn\'t arrive.',
  'no-login': 'SSH on the box answers, but the login doesn\'t finish.',
  'commands-hang': 'The SSH login worked, but a command on the box didn\'t finish.',
  'port-taken': 'Another program on the box uses port 22, and the installer couldn\'t stop it.',
  'not-running': 'The SSH program on the box didn\'t start.',
  'key-refused': 'The box didn\'t accept the SSH key of this computer.',
  'commands-fail': 'The SSH login worked, but the box didn\'t run the commands.',
  'no-reply': 'The box isn\'t answering. Check that it\'s on and that its network cable is in. ' +
    'Then try again.',
  unknown: 'The cause isn\'t known yet.'
}

export const keptLines = ({returnsToFreetvbox = false} = {}) => [
  'Freetvbox stays on the box for now. Leave the box on.',
  returnsToFreetvbox
    ? 'If the box restarts or loses power, it goes back to the start-up settings from before this ' +
      'install. Then you need to run the install again.'
    : 'If the box restarts or loses power, the TV shows the Service Mode screen. Then you need to ' +
      'run the install again.']

export const sshStopPage = ({cause, tvWorked, returnsToFreetvbox}) => ({
  title: SSH_TITLE,
  message: SSH_MESSAGE,
  tvLine: tvWorked ? TV_WORKED : null,
  cause: SSH_CAUSES[cause] ?? SSH_CAUSES.unknown,
  kept: keptLines({returnsToFreetvbox})
})

export const pageText = ({message, tvLine, cause, kept}) =>
  [message, tvLine, cause, ...kept].filter(Boolean)

export const REMOVE_QUESTION = 'Remove Freetvbox from this box? This deletes Freetvbox and ' +
  'everything it recorded. Your Fetch recordings stay. The box restarts in Service Mode.'

export const REMOVE_KEEPS_QUESTION = 'Remove Freetvbox from this box? The box restarts in Service ' +
  'Mode. The files from an earlier install stay on the hard drive, but they don\'t run. Your ' +
  'Fetch recordings stay too.'

export const removePrompt = (question) => ({kind: 'confirm', title: 'Remove Freetvbox from this box?',
  detail: question.replace(/^[^?]*\? /, ''), yesLabel: 'Remove Freetvbox', noLabel: 'Keep it',
  cautious: true, warning: true})

export const REMOVED_MESSAGE = 'Freetvbox is removed from this box.'

export const removedAdvice = ({filesRemoved}) => (filesRemoved ? ''
  : 'The Freetvbox files stay on the hard drive, but they don\'t run. ') +
  'The box restarts in Service Mode with the Fetch software.'

export const NOT_REMOVED_ADVICE = 'Switch the box off at the wall and on again. It then starts in ' +
  'Service Mode, and Freetvbox doesn\'t run.'

export const RESTARTED_MESSAGE = 'The box restarted before the install was finished.'
