import {sourcesHtml} from '../../installer-app/src/renderer/settings-source.js'

export const renderedWords = ({sources, source = 'last-install'}) =>
  sourcesHtml({sources, source}).split('<')
    .map((part) => part.slice(part.indexOf('>') + 1)).join('').replace(/\s+/g, ' ')
