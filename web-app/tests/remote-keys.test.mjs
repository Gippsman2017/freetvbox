import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'

const FETCH_BUTTONS = {
  'Numbers': 'numbers', 'Standby': 'power', 'Volume +': 'volup', 'Mute': 'mute',
  'Volume -': 'voldown', 'Red': 'red', 'Green': 'green', 'Yellow': 'yellow', 'Blue': 'blue',
  'Channel up': 'chup', 'TV Guide': 'guide', 'Channel down': 'chdown', 'Info': 'info',
  'Text': 'text', 'Voice': 'mic', 'Menu': 'menu', 'Up': 'up', 'Down': 'down', 'Left': 'left',
  'Right': 'right', 'Select': 'ok', 'Back': 'back', 'Exit': 'exit', 'Rewind': 'rewind',
  'Pause/Play': 'playpause', 'Forward': 'forward', 'Stop': 'stop', 'Record': 'record',
  'Netflix': 'netflix', 'Apps': 'apps', '0': '0', '1': '1', '2': '2', '3': '3', '4': '4',
  '5': '5', '6': '6', '7': '7', '8': '8', '9': '9', 'Clear': 'clear',
}

const read = (path) => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8')

const quotedNamesIn = (text) => new Set([...text.matchAll(/"([a-z0-9]+)"/g)]
  .map(([, name]) => name))

const webRouteNames = () => {
  const table = read('web-app/api.c').match(/key_routes\[\] = \{([\s\S]*?)\n\};/)[1]
  return new Set([...table.matchAll(/\{"([a-z0-9]+)", "\/key\//g)].map(([, name]) => name))
}

const freetvboxdKeyNames = () => {
  const table = read('freetvboxd/bt_keymap.c')
    .match(/key_names\[UI_KEY_COUNT\] = \{([\s\S]*?)\};/)[1]
  return quotedNamesIn(table)
}

test('Every Fetch button has a freetvboxd key name', () => {
  const names = freetvboxdKeyNames()
  for (const [button, key] of Object.entries(FETCH_BUTTONS)) {
    assert.ok(names.has(key), `${button} → ${key}`)
  }
})

test('Every Fetch button can be sent through the web app', () => {
  const routes = webRouteNames()
  for (const [button, key] of Object.entries(FETCH_BUTTONS)) {
    assert.ok(routes.has(key), `${button} → ${key}`)
  }
})

test('Every web app key name except fastforward is a freetvboxd key name', () => {
  const names = freetvboxdKeyNames()
  const unknown = [...webRouteNames()].filter((key) => key !== 'fastforward' && !names.has(key))
  assert.deepEqual(unknown, [])
})

test('Every key on the Remote page is a web app key', () => {
  const routes = webRouteNames()
  const pageKeys = [...read('web-app/web/index.html').matchAll(/data-key="([^"]+)"/g)]
    .map(([, key]) => key)
  assert.deepEqual(pageKeys.filter((key) => !routes.has(key)), [])
})

const PHONE_LEAVES_OFF = new Set(['numbers', 'mic', 'netflix', 'apps', 'clear'])

test('The Remote page offers every Fetch button except the ones a phone leaves off', () => {
  const page = read('web-app/web/index.html')
  const missing = Object.values(FETCH_BUTTONS)
    .filter((key) => !PHONE_LEAVES_OFF.has(key) && key !== 'forward')
    .filter((key) => !page.includes(`data-key="${key}"`))
  assert.deepEqual(missing, [])
  assert.ok(page.includes('data-key="forward"') || page.includes('data-key="fastforward"'))
})
