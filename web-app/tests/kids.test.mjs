import {test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const {bedtimeChoices, chosenText, introOf, kidsOffered, kidsSummary, morningChoices} =
  await import('../web/kids.js')
const {kidsPinText} = await import('../web/on-tv.js')
const {pagesIn, parentAddress, parentLabel, routeOf} = await import('../web/settings-routes.js')

test('Kids is in the first list of Settings, and its old address still opens it', () => {
  const route = routeOf('#settings/kids-menu')
  assert.equal(route.group.label, 'Kids')
  assert.equal(route.address, undefined)
  assert.equal(parentAddress(route), '#settings')
  assert.equal(parentLabel(route), 'Settings')
  assert.equal(pagesIn('system').some(({key}) => key === 'kids-menu'), false)
})

test('other pages keep their group as the way back', () => {
  assert.equal(parentLabel(routeOf('#settings/about')), 'System')
  assert.equal(parentLabel(routeOf('#settings/system')), 'Settings')
})

test('the page is offered only when the box has the kids menu', () => {
  assert.equal(kidsOffered(null), false)
  assert.equal(kidsOffered({available: false}), false)
  assert.equal(kidsOffered({available: true}), true)
})

test('bedtimes run from 4:00pm to 11:45pm and mornings from 4:00am to 11:45am', () => {
  const bedtimes = bedtimeChoices(12)
  assert.deepEqual(bedtimes[0], ['16:00', '4:00pm'])
  assert.deepEqual(bedtimes.at(-1), ['23:45', '11:45pm'])
  assert.equal(bedtimes.length, 32)
  assert.deepEqual(morningChoices(12)[0], ['04:00', '4:00am'])
  assert.deepEqual(morningChoices(24).at(-1), ['11:45', '11:45'])
})

test('the summaries name the choices', () => {
  assert.equal(kidsSummary({available: false}), null)
  assert.equal(kidsSummary({available: true, opens: 'off', locked: true}), 'Off')
  assert.equal(kidsSummary({available: true, opens: 'from_menu', locked: true}), 'On')
  assert.equal(kidsSummary({available: true, opens: 'power_on', locked_now: true}), 'On, locked')
  assert.equal(chosenText([]), 'None chosen')
  assert.equal(chosenText(['a', 'b']), '2 chosen')
})

test('the PIN question names what plays next', () => {
  assert.equal(kidsPinText('ABC NEWS'),
    'The kids menu is open on the TV. The PIN opens the full menu, then plays ABC NEWS.')
})

test('the intro shows its two choices from the settings', () => {
  assert.equal(introOf(null), null)
  assert.equal(introOf({clock: 12}), null)
  assert.deepEqual(introOf({kids_intro: true, kids_intro_music: false}), {plays: true, music: false})
})
