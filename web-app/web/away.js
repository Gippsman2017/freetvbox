const ON_THE_TV = 'Settings, then Network'

const STATE_TEXT = {
  'setting-up': 'Setting up',
  'setup-failed': 'Not set up',
  starting: 'Starting',
  'sign-in': 'Waiting for sign-in on the TV',
  on: 'On',
}

export const awayDetails = (tailnet) => {
  if (!tailnet) return null
  if (tailnet.state === 'off') {
    return {rows: [], detail: 'Off. To use the web app when you are out, turn on Away from home ' +
      `on the TV (${ON_THE_TV}).`}
  }
  if (tailnet.state === 'on') return onDetails(tailnet)
  return {
    rows: [['State', stateText(tailnet)]],
    detail: `Finish on the TV: ${ON_THE_TV}, then Away from home.`,
  }
}

export const awayFact = (tailnet) => {
  if (!tailnet) return null
  return tailnet.state === 'on' ? addressOf(tailnet) : stateText(tailnet) || 'Off'
}

export const awaySummary = (tailnet) => tailnet ? stateText(tailnet) || 'Off' : null

const onDetails = (tailnet) => {
  const address = addressOf(tailnet)
  return {
    rows: [['State', 'On'], ['Address', address],
      tailnet.account && ['Tailscale account', tailnet.account]].filter(Boolean),
    detail: `Away from home, open \`${address}\` in a browser with the Tailscale app on. ` +
      `Pair each device at this address once while you are at home: open it with Tailscale on ` +
      `and type the code from the TV. Turn it on or off on the TV: ${ON_THE_TV}.`,
  }
}

const stateText = (tailnet) => {
  const text = STATE_TEXT[tailnet.state]
  return tailnet.state === 'setting-up' && tailnet.percent ? `${text} (${tailnet.percent}%)` : text
}

const addressOf = (tailnet) => `http://${tailnet.name || 'freetvbox'}`
