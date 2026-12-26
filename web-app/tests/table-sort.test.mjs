import {test} from 'node:test'
import assert from 'node:assert/strict'
import {DEFAULT_GAME_SORT, DEFAULT_SORT, GAME_SORT_CHOICES, nextGameSort, nextSort, sortedGames, validGameSort,
  sortedRecordingRows, validSort} from '../web/table-sort.js'

const recording = (title, subtitle, start, size = 1) => ({title, subtitle, start, size,
  duration: 1800, channel: 'ABC TV'})

const recordings = [
  recording('harbour Patrol', 'Storm Season', 300, 3),
  recording('Coastal Kitchen', 'Smoke', 100, 9),
  recording('harbour Patrol', 'The Night Ferry', 200, 2),
  recording('Backyard Builders', 'Deck Wars', 400, 5),
]

const titlesOf = (rows) => rows.map(({recording: {title, subtitle}}) => `${title}/${subtitle}`)

test('The default sort groups by show A to Z with the newest episode first', () => {
  const rows = sortedRecordingRows(recordings, DEFAULT_SORT)
  assert.deepEqual(titlesOf(rows), ['Backyard Builders/Deck Wars', 'Coastal Kitchen/Smoke',
    'harbour Patrol/Storm Season', 'harbour Patrol/The Night Ferry'])
  assert.deepEqual(rows.map(({showTitle}) => showTitle), [true, true, true, false])
})

test('A second click on the show column reverses the groups', () => {
  const rows = sortedRecordingRows(recordings, nextSort(DEFAULT_SORT, 'show'))
  assert.deepEqual(titlesOf(rows).slice(0, 2),
    ['harbour Patrol/Storm Season', 'harbour Patrol/The Night Ferry'])
})

test('The date column sorts newest first, then oldest first', () => {
  const newest = nextSort(DEFAULT_SORT, 'recorded')
  assert.deepEqual(newest, {key: 'recorded', descending: true})
  assert.deepEqual(sortedRecordingRows(recordings, newest).map(({recording}) => recording.start),
    [400, 300, 200, 100])
  const oldest = nextSort(newest, 'recorded')
  assert.deepEqual(sortedRecordingRows(recordings, oldest).map(({recording}) => recording.start),
    [100, 200, 300, 400])
})

test('Other columns sort ascending first and show the title on every row', () => {
  const rows = sortedRecordingRows(recordings, nextSort(DEFAULT_SORT, 'size'))
  assert.deepEqual(rows.map(({recording}) => recording.size), [2, 3, 5, 9])
  assert.ok(rows.every(({showTitle}) => showTitle))
})

test('A stored sort that is not valid falls back to the default', () => {
  assert.deepEqual(validSort({key: 'nope'}), DEFAULT_SORT)
  assert.deepEqual(validSort(null), DEFAULT_SORT)
  assert.deepEqual(validSort({key: 'size', descending: 1}), {key: 'size', descending: true})
})

const game = (name, system, added, lastPlayed = 0, bytes = 1) => ({name, system, bytes,
  file: `${name}.rom`, added, last_played: lastPlayed})

const games = [
  game('Concentration Room', 'NES', 30),
  game('Thwaite', 'NES', 10, 500),
  game('AIRPLANZ', 'Game Boy', 20, 900),
  game('libbet', 'Game Boy', 40),
]

const namesOf = (sort) => sortedGames(games, sort).map(({name}) => name)

test('Each Your games order from the TV is one column and direction', () => {
  const orders = Object.fromEntries(GAME_SORT_CHOICES.map(({label, sort}) => [label, namesOf(sort)]))
  assert.deepEqual(orders['By console'], ['Concentration Room', 'Thwaite', 'AIRPLANZ', 'libbet'])
  assert.deepEqual(orders['A–Z'], ['AIRPLANZ', 'Concentration Room', 'libbet', 'Thwaite'])
  assert.deepEqual(orders['Z–A'], ['Thwaite', 'libbet', 'Concentration Room', 'AIRPLANZ'])
  assert.deepEqual(orders['Last played'], ['AIRPLANZ', 'Thwaite', 'Concentration Room', 'libbet'])
  assert.deepEqual(orders['Newest first'], ['libbet', 'Concentration Room', 'AIRPLANZ', 'Thwaite'])
  assert.deepEqual(orders['Oldest first'], ['Thwaite', 'AIRPLANZ', 'Concentration Room', 'libbet'])
})

test('Games never played stay last when the last played column reverses', () => {
  const oldest = namesOf({key: 'last_played', descending: false})
  assert.deepEqual(oldest.slice(0, 2), ['Thwaite', 'AIRPLANZ'])
})

test('Date columns start newest first and other game columns start ascending', () => {
  assert.deepEqual(nextGameSort(DEFAULT_GAME_SORT, 'added'), {key: 'added', descending: true})
  assert.deepEqual(nextGameSort(DEFAULT_GAME_SORT, 'name'), {key: 'name', descending: false})
  assert.deepEqual(nextGameSort({key: 'name', descending: false}, 'name'),
    {key: 'name', descending: true})
  assert.deepEqual(validGameSort({key: 'nope'}), DEFAULT_GAME_SORT)
})
