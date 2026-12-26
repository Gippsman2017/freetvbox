export const CONNECTING = 'Connecting to the box…'
export const MOVING = 'Moving the box to your home network…'

export const NEARBY_BOX = {
  message: 'Your box is on this network.',
  advice: 'Type its IP address from the TV.',
}

export const USING_LAST_ADDRESS = 'This computer still has the second address from last time, ' +
  'so it needs no password now.'

export const stayedAddress = (platform) => ({
  message: 'The second address is still on this computer.',
  advice: `Your usual address is unchanged. ${restartAdvice(platform)}`,
})

export const addressFromLastTime = ({address, platform}) => ({
  message: 'There\'s a spare address on this computer.',
  advice: `${exact(address)} is left over from last time. Your usual address is unchanged. ` +
    restartAdvice(platform),
})

export const MAC_PASSWORD_LINE = 'Freetvbox Installer needs your password to give this Mac a ' +
  'second network address for up to 2 minutes.'

export const secondAddressQuestion = (platform) => {
  const {computer, permission} = computerOn(platform)
  return {
    title: 'Let the installer reach the box',
    detail: `In Service Mode, this ${computer} can't reach the box on its own. To carry on, ` +
      `the installer adds a second network address to this ${computer} for up to 2 minutes, ` +
      `then takes it away again. Your Wi-Fi and internet keep working. ${permission}`,
    yesLabel: 'Continue',
    noLabel: 'Cancel',
  }
}

export const passwordPrompt = (platform) =>
  `Your ${platform === 'darwin' ? 'Mac ' : ''}password, to add the address: `

export const reachFailure = ({reason, ...details}) => {
  const {message, advice} = FAILURES[reason](details)
  return Object.assign(new Error(message), {code: reason, advice})
}

export const plainWords = (text) => String(text ?? '').replaceAll('`', '')

const restartAdvice = (platform) => platform === 'win32'
  ? 'To clear the second one, choose Restart in Windows, not Shut down.'
  : 'A restart clears the second one.'

const exact = (text) => `\`${text}\``

const COMPUTERS = {
  darwin: {computer: 'Mac', permission: 'You\'ll need your Mac password.'},
  win32: {computer: 'PC', permission: 'Click Yes when Windows asks about Windows PowerShell.'},
  linux: {computer: 'computer', permission: 'You\'ll need your password.'},
}

const computerOn = (platform) => COMPUTERS[platform] ?? COMPUTERS.linux

const FAILURES = {
  cancelled: () => ({message: 'You cancelled, so nothing was changed on this computer.',
    advice: 'The installer needs the second network address to reach the box. Run the same ' +
      'command to try again.'}),
  stopped: ({isUndone, isCancel}) => ({
    message: `${isCancel ? 'You cancelled the connection.' : 'You pressed Ctrl+C.'}${isUndone ? ' The network change is undone.' : ''}`,
    advice: 'Run the same command to try again.'}),
  refused: () => ({message: 'The network change wasn\'t allowed.',
    advice: 'Check the password, and that this account is an administrator of this computer. ' +
      'Then try again.'}),
  unavailable: () => ({message: 'This computer didn\'t take the second address.',
    advice: 'Try again, or install from another computer.'}),
  'no-sudo': ({card, address}) => ({message: 'This computer has no sudo.',
    advice: 'As root, enter this line, then try again: ' +
      exact(`ip addr add ${address}/24 dev ${card} valid_lft 1800 preferred_lft 1800`)}),
  'no-reply': ({host}) => ({message: `No reply from ${exact(host)}.`,
    advice: 'The box is on your network, so check the address on the TV. It changes each time ' +
      'the box restarts.'}),
  'not-here': () => ({message: 'The box isn\'t on this network.',
    advice: 'Check the cable from the box to your router. Use your main Wi-Fi, not a guest ' +
      'network, and turn off any VPN. If that doesn\'t help, plug this computer into the ' +
      'router too.'}),
  busy: () => ({message: 'Another installer may be using this box.',
    advice: 'Close it, wait a moment, then try again.'}),
  overlaps: ({host}) => ({message: `This computer can't use ${exact(host)}.`,
    advice: 'Switch the box off and on at the wall. The TV then shows a new address to type.'}),
  'no-lease': () => ({message: 'Your router didn\'t give the box an address.',
    advice: 'Plug the box into your router, not into this computer. Then try again.'}),
  'not-moved': () => ({message: 'The box didn\'t take a home address.',
    advice: 'Switch the box off and on at the wall. Then type the new address from the TV.'}),
  'asks-password': ({host}) => ({message: `${exact(host)} asks for a password.`,
    advice: 'A box in Service Mode doesn\'t. Check the address on the TV, then try again.'}),
  'other-network': () => ({message: 'The box is on a different network.',
    advice: 'Connect the box and this computer to the same router, then try again.'}),
  'too-slow': () => ({message: 'The box stopped answering.',
    advice: 'Check the cable from the box to your router and the address on the TV, then try ' +
      'again.'}),
}
