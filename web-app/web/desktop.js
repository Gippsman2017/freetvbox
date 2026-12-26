import {el} from './dom.js'

export const DESKTOP = '(min-width: 1024px)'

export const isDesktop = () => matchMedia(DESKTOP).matches

export const sortHeader = ({column: {key, label, number}, sort, onChoose}) => {
  const active = sort.key === key
  const order = sort.descending ? 'descending' : 'ascending'
  const button = el('button', {class: 'sort-button', type: 'button', 'data-sort': key},
    label, active && sortArrow(sort.descending))
  button.addEventListener('click', () => onChoose(key))
  return el('span', {class: `sort-head${number ? ' number-head' : ''}`, role: 'columnheader',
    'aria-sort': active ? order : 'none'}, button)
}

const sortArrow = (descending) => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
  svg.setAttribute('viewBox', '0 0 24 24')
  svg.setAttribute('class', 'sort-arrow')
  svg.setAttribute('aria-hidden', 'true')
  const path = document.createElementNS('http://www.w3.org/2000/svg', 'path')
  path.setAttribute('d', descending ? 'M6 9l6 6 6-6' : 'M6 15l6-6 6 6')
  svg.append(path)
  return svg
}
