import {withAdvice} from './ui.js'

export const anotherBox = () => withAdvice(new Error('Another box has this address now. ' +
  'Nothing was changed.'), 'Search for the box again, then choose it.')

export const requireSameBox = ({expected, mac}) => {
  if (!expected || sameMac(expected, mac)) return
  throw anotherBox()
}

export const sameMac = (left, right) => Boolean(left && right) &&
  left.toLowerCase() === right.toLowerCase()
