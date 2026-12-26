import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import {SETTINGS_GROUPS, SETTINGS_PAGES, addressOf, backActionOf, boxSummaries, hashOf,
  pageAddress, parentAddress, routeOf, tabsOf} from '../web/settings-routes.js'

test('the Settings index lists the groups of the TV in the TV order', () => {
  assert.deepEqual(SETTINGS_GROUPS.map(({label}) => label), ['System', 'Channels',
    'Recordings', 'Picture and sound', 'Power and remote', 'Network', 'Games', 'Kids'])
  const tvSource = readFileSync(new URL('../../ui/ui_settings.c', import.meta.url), 'utf8')
  const tvGroups = [...tvSource.slice(tvSource.indexOf('static const struct setting_group groups['))
    .matchAll(/^ {2}\{"([^"]+)", LEVEL_/gm)].map(([, title]) => title)
  assert.deepEqual(tvGroups.slice(0, SETTINGS_GROUPS.length), SETTINGS_GROUPS.map(({label}) => label))
})

test('each view address opens its own view, and an unknown address opens the Remote', () => {
  for (const view of ['remote', 'on-now', 'live-radio', 'guide', 'radio-guide', 'recordings',
    'scheduled', 'deleted', 'watch', 'games']) {
    assert.deepEqual(routeOf(`#${view}`), {view})
  }
  assert.deepEqual(routeOf(''), {view: 'remote'})
  assert.deepEqual(routeOf('#statusbar'), {view: 'remote'})
})

test('a Settings address names the index, a group or a page', () => {
  assert.deepEqual(routeOf('#settings'), {view: 'settings'})
  assert.equal(routeOf('#settings/channels').group.label, 'Channels')
  const lock = routeOf('#settings/settings-lock')
  assert.equal(lock.page.label, 'Settings lock')
  assert.equal(lock.group.key, 'system')
  assert.equal(routeOf('#settings/unknown').address, '#settings')
})

test('every Settings page has its own address in one group', () => {
  const keys = SETTINGS_PAGES.map(({key}) => key)
  assert.equal(new Set(keys).size, keys.length)
  const groups = SETTINGS_GROUPS.map(({key}) => key)
  for (const page of SETTINGS_PAGES) {
    assert.ok(groups.includes(page.group), page.key)
    assert.ok(!groups.includes(page.key), `${page.key} is also a group`)
    const route = routeOf(pageAddress(page))
    assert.equal(route.page?.key ?? route.view, page.view ?? page.key)
  }
})

test('the old addresses open the moved pages', () => {
  assert.equal(routeOf('#status').address, '#settings/status')
  assert.equal(routeOf('#status/developer-access').address, '#settings/ssh-access')
  assert.equal(routeOf('#settings/developer-access').address, '#settings/ssh-access')
  assert.equal(routeOf('#status/this-device').address, '#settings/this-device')
  assert.equal(routeOf('#status/tuners').address, '#settings/status')
  assert.equal(routeOf('#status/network').address, '#settings/network')
  assert.equal(routeOf('#status/unknown').address, '#settings/status')
  assert.equal(routeOf('#radio').address, '#live-radio')
  assert.equal(routeOf('#settings/watch').address, '#watch')
  assert.equal(routeOf('#settings/your-games').address, '#games')
  assert.deepEqual(routeOf('#watch'), {view: 'watch'})
  assert.deepEqual(routeOf('#games'), {view: 'games'})
})

test('addressOf and routeOf agree', () => {
  for (const hash of ['#remote', '#settings', '#settings/network', '#settings/about']) {
    assert.equal(addressOf(routeOf(hash)), hash)
  }
})

test('a page goes back to its group, and a group goes back to the index', () => {
  assert.equal(parentAddress(routeOf('#settings/about')), '#settings/system')
  assert.equal(parentAddress(routeOf('#settings/system')), '#settings')
  assert.equal(parentAddress(routeOf('#settings')), null)
})

test('the back link goes back in history only when the page opened from its parent', () => {
  assert.equal(backActionOf({cameFrom: '#settings', parent: '#settings'}), 'history')
  assert.equal(backActionOf({cameFrom: '#remote', parent: '#settings'}), 'navigate')
  assert.equal(backActionOf({cameFrom: '', parent: '#settings'}), 'navigate')
  assert.equal(backActionOf({cameFrom: undefined, parent: '#settings'}), 'navigate')
})

test('each view marks the tab it belongs to, with a fallback for tabs a screen size hides', () => {
  assert.deepEqual(tabsOf('remote'), ['remote'])
  assert.deepEqual(tabsOf('live-radio'), ['on-now', 'remote'])
  assert.deepEqual(tabsOf('radio-guide'), ['guide'])
  assert.deepEqual(tabsOf('scheduled'), ['recordings'])
  assert.deepEqual(tabsOf('deleted'), ['recordings'])
  assert.deepEqual(tabsOf('watch'), ['settings'])
  assert.deepEqual(tabsOf('games'), ['games', 'settings'])
})

test('hashOf keeps only the part of an address after #', () => {
  assert.equal(hashOf('http://box/#settings'), '#settings')
  assert.equal(hashOf('http://box/'), '')
})

test('the Settings rows show a short value for each group and page', () => {
  const summaries = boxSummaries({
    freetvboxd: {version: '0.64.0', developer: {enabled: false}, tailnet: {state: 'on'},
      tuners: [{state: 'streaming'}, {state: 'idle'}, {state: 'live'}, {state: 'idle'}]},
    network: {kind: 'wifi'},
  })
  assert.deepEqual(summaries, {system: 'Version 0.64.0', about: '0.64.0', status: '2 tuners in use',
    network: 'Wi-Fi', 'away-from-home': 'On', 'ssh-access': 'Off'})
  assert.equal(boxSummaries({freetvboxd: {tuners: [{state: 'live'}, {state: 'idle'}]}}).status,
    '1 tuner in use')
})

test('the Settings rows say when the box gives no answer', () => {
  const summaries = boxSummaries({})
  assert.equal(summaries.status, 'No response')
  assert.equal(summaries.network, 'Offline')
  assert.equal(summaries.system, 'No response')
  assert.equal(summaries['away-from-home'], null)
})
