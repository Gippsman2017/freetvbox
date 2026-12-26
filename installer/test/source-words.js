import {sourcesHtml} from '../../installer-app/src/renderer/settings-source.js'

export const renderedWords = ({sources, source = 'last-install'}) =>
  sourcesHtml({sources, source}).replace(/<[^>]+>/g, '').replace(/\s+/g, ' ')
