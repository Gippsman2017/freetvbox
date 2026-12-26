import {$, el, trashIcon} from './dom.js'
import {countText, dayText, factsIn, joinWholeFacts, sizeText} from './format.js'
import {sortHeader} from './desktop.js'
import {DEFAULT_GAME_SORT, GAME_COLUMNS, GAME_SORT_CHOICES, nextGameSort, sortedGames,
  validGameSort} from './table-sort.js'

const SORT_KEY = 'freetvbox.gamesSort'

const state = {games: [], desktop: false, onDelete: null, sort: null}

export const renderGames = ({games, desktop, onDelete}) => {
  Object.assign(state, {games, desktop, onDelete})
  state.sort ??= readSort()
  draw()
}

const draw = (focusKey) => {
  const sorted = sortedGames(state.games, state.sort)
  const table = $('games-table')
  table.setAttribute('role', 'table')
  table.setAttribute('aria-label', 'Games')
  const showTable = state.desktop && sorted.length
  table.replaceChildren(...(showTable ? [tableHead(), ...sorted.map(tableRow)] : []))
  $('games-list').replaceChildren(...(showTable ? [] : listContent(sorted)))
  drawSortSelect()
  if (focusKey) table.querySelector(`[data-sort="${focusKey}"]`)?.focus()
}

const listContent = (sorted) => (sorted.length
  ? sorted.map(listRow)
  : [el('p', {class: 'empty'}, 'No games added yet.')])

const tableHead = () => el('div', {class: 'recording-row head', role: 'row'},
  ...GAME_COLUMNS.map((column) => sortHeader({column, sort: state.sort, onChoose: chooseSort})),
  el('span', {role: 'columnheader'}, el('span', {class: 'visually-hidden'}, 'Actions')))

const tableRow = (game) => {
  const cell = (className, text) => el('span', {class: className, role: 'cell'}, text)
  return el('div', {class: 'recording-row first', role: 'row'},
    cell('recording-show', game.name),
    cell('recording-fact', game.system),
    cell('recording-fact', game.last_played ? dayText(game.last_played) : 'Never'),
    cell('recording-fact', dayText(game.added)),
    cell('recording-fact number', sizeText(game.bytes)),
    el('span', {class: 'recording-actions', role: 'cell'}, removeButton(game)))
}

const listRow = (game) => el('div', {class: 'card episode'},
  el('div', {class: 'episode-text'},
    el('p', {class: 'episode-name'}, game.name),
    el('p', {class: 'detail'}, factsLine(listDetail(game)))),
  removeButton(game))

const listDetail = (game) => joinWholeFacts([game.system, sizeText(game.bytes),
  game.last_played && `Played ${dayText(game.last_played)}`])

const factsLine = (text) => el('span', {class: 'facts'}, ...factsIn(text).map((fact, index) =>
  el('span', {class: 'fact'}, index > 0 && el('span', {class: 'fact-dot'}, ' · '), fact)))

const removeButton = (game) => {
  const button = el('button', {class: 'icon-button', type: 'button',
    'aria-label': `Delete ${game.name}`}, trashIcon())
  button.addEventListener('click', () => state.onDelete?.(game))
  return button
}

const drawSortSelect = () => {
  const select = $('games-sort')
  const showSelect = !state.desktop && state.games.length > 1
  select.hidden = !showSelect
  if (select.options.length !== GAME_SORT_CHOICES.length) {
    select.replaceChildren(...GAME_SORT_CHOICES.map(({label}, index) =>
      el('option', {value: String(index)}, label)))
  }
  select.value = String(Math.max(0, choiceIndexOf(state.sort)))
}

const choiceIndexOf = (sort) => GAME_SORT_CHOICES.findIndex((choice) =>
  choice.sort.key === sort.key && choice.sort.descending === sort.descending)

export const wireGamesSort = () => {
  $('games-sort').addEventListener('change', (event) => {
    state.sort = GAME_SORT_CHOICES[Number(event.target.value)].sort
    writeSort(state.sort)
    draw()
  })
}

const chooseSort = (key) => {
  state.sort = nextGameSort(state.sort, key)
  writeSort(state.sort)
  draw(key)
}

export const gamesSummary = (games, free) => (games.length
  ? `${countText(games.length, 'game')} · ${sizeText(free)} free on the box`
  : '')

const readSort = () => {
  try {
    return validGameSort(JSON.parse(localStorage.getItem(SORT_KEY)))
  } catch {
    return DEFAULT_GAME_SORT
  }
}

const writeSort = (sort) => {
  try {
    localStorage.setItem(SORT_KEY, JSON.stringify(sort))
  } catch {}
}
