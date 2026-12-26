const COMMAND = {copy: 'Copy the command', copied: 'Command copied',
  select: 'Select the command, then copy it.'}
const SETTINGS = {copy: 'Copy the settings', copied: 'Settings copied',
  select: 'Select the settings, then copy them.'}
const ADDRESS = {copy: 'Copy the address', copied: 'Address copied',
  select: 'Select the address, then copy it.'}
const HEADER_NAME = {copy: 'Copy the header name', copied: 'Header name copied',
  select: 'Select the header name, then copy it.'}
const HEADER_VALUE = {copy: 'Copy the header value', copied: 'Header value copied',
  select: 'Select the header value, then copy it.'}

const json = (value) => JSON.stringify(value, null, 2)

const CLAUDE_CODE = {key: 'claude-code', label: 'Claude Code', blocks: [
  {text: 'Run this in a terminal on a computer on your home network.'},
  {...COMMAND, main: true, code: 'claude mcp add --scope user --transport http freetvbox ' +
    'http://{address}/mcp --header "Authorization: Bearer {key}"'},
  {text: 'Then start Claude Code and type `/mcp`. The line `freetvbox` must say `connected`.'},
]}

const CLAUDE_DESKTOP = {key: 'claude-desktop', label: 'Claude Desktop', blocks: [
  {steps: [
    'Install Node.js (LTS) from `nodejs.org`.',
    'In Claude Desktop, open Settings › Developer and choose Edit Config.',
    'Paste this into the file `claude_desktop_config.json` and save it.',
  ]},
  {...SETTINGS, main: true, code: json({mcpServers: {freetvbox: {
    command: 'npx',
    args: ['-y', 'mcp-remote@0.19.0', 'http://{address}/mcp', '--header',
      'Authorization:${AUTH_HEADER}', '--allow-http', '--no-oauth'],
    env: {AUTH_HEADER: 'Bearer {key}'},
  }}})},
  {text: 'Quit Claude Desktop fully, then open it again.'},
  {text: 'If the file already has `mcpServers`, add only the `freetvbox` part inside it.'},
  {text: 'Do not use Add custom connector. That connects from the internet and cannot reach ' +
    'your box.'},
]}

const OTHER_APPS = {key: 'other-apps', label: 'Other apps', blocks: [
  {text: 'Most apps ask for these. The app must run on a computer on your home network. Web and ' +
    'phone apps cannot reach the box.'},
  {text: 'Type: HTTP (Streamable HTTP)'},
  {...ADDRESS, label: 'Address', code: 'http://{address}/mcp'},
  {...HEADER_NAME, label: 'Header name', code: 'Authorization'},
  {...HEADER_VALUE, label: 'Header value', code: 'Bearer {key}'},
  {text: 'Many apps take this JSON.'},
  {...SETTINGS, code: json({mcpServers: {freetvbox: {
    type: 'http',
    url: 'http://{address}/mcp',
    headers: {Authorization: 'Bearer {key}'},
  }}})},
]}

const SETUPS = [CLAUDE_CODE, CLAUDE_DESKTOP, OTHER_APPS]

export const setupsFor = ({address, key}) => SETUPS.map((setup) => ({...setup,
  blocks: setup.blocks.map((block) => {
    if (block.steps) return {steps: block.steps.map(withoutLoneLastWord)}
    if (block.text) return {text: withoutLoneLastWord(block.text)}
    return {...block, code: block.code.replaceAll('{address}', address).replaceAll('{key}', key)}
  })}))

const withoutLoneLastWord = (text) => text.replace(/ (\S+)$/, '\u00a0$1')
