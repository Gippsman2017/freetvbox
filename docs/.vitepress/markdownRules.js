const noBreakSpace = '\u00a0'
const longestUnbrokenCellCode = 28
const commandLanguages = new Set(['sh', 'bash', 'shell', 'powershell', 'bat', 'cmd'])
const colouredDot = /(Red|Green|Yellow|Blue)[ \u00a0]●/g

const eachInline = (tokens, visit) =>
  tokens.filter(({ type }) => type === 'inline').forEach((token) => visit(token.children))

export const hideContentsList = (md) => {
  md.core.ruler.push('hide-contents-list', (state) => {
    const { tokens } = state
    const start = tokens.findIndex(({ type }, index) =>
      type === 'heading_open' && tokens[index + 1].content === 'Contents')
    if (start === -1 || tokens[start + 3]?.type !== 'bullet_list_open') return
    const end = tokens.findIndex(({ type, level }, index) =>
      index > start && type === 'bullet_list_close' && level === 0)
    state.tokens = tokens.toSpliced(start, end - start + 1)
  })
}

export const keepPathArrowsOffLineStarts = (md) => {
  md.core.ruler.push('keep-path-arrows-off-line-starts', ({ tokens }) => {
    eachInline(tokens, (children) => children
      .filter(({ type }) => type === 'text')
      .forEach((child) => { child.content = child.content.replaceAll(' ›', `${noBreakSpace}›`) }))
  })
}

export const colourKeyDots = (md) => {
  md.core.ruler.push('colour-key-dots', ({ tokens }) => {
    eachInline(tokens, (children) => children
      .filter(({ type, content }) => ['text', 'html_inline'].includes(type) && content.includes('●'))
      .forEach((child) => {
        const html = child.type === 'text' ? md.utils.escapeHtml(child.content) : child.content
        child.type = 'html_inline'
        child.content = html.replace(colouredDot, dotBesideColour)
      }))
  })
}

export const wrapLongCodeInTables = (md) => {
  md.core.ruler.push('wrap-long-code-in-tables', ({ tokens }) => {
    tokens
      .filter(({ type }, index) => type === 'inline' && tokens[index - 1]?.type === 'td_open')
      .flatMap(({ children }) => children)
      .forEach(letLongCodeWrap)
  })
}

export const scrollTablesInFrame = (md) => {
  md.renderer.rules.table_open = () => '<div class="table-frame" tabindex="0"><table>\n'
  md.renderer.rules.table_close = () => '</table></div>\n'
}

export const wrapCommandsAtSlashes = {
  name: 'wrap-commands-at-slashes',
  postprocess: (html, { lang }) => {
    if (!commandLanguages.has(lang)) return html
    return html.replace(/>[^<]+</g, (text) => text.replace(/(?<!\/)\/(?=[\w<])/g, '/<wbr>'))
  }
}

const letLongCodeWrap = (child) => {
  if (child.type === 'code_inline' && child.content.length > longestUnbrokenCellCode) {
    child.attrJoin('class', 'can-wrap')
    return
  }
  const isRenderedCode = child.type === 'html_inline' && child.content.startsWith('<code>')
  if (!isRenderedCode || visibleLength(child.content) <= longestUnbrokenCellCode) return
  child.content = child.content.replace('<code>', '<code class="can-wrap">')
}

const visibleLength = (html) => html.replace(/<[^>]*>/g, '').replace(/&\w+;/g, ' ').length

const dotBesideColour = (match, colour) =>
  `${colour}${noBreakSpace}<span class="key-dot key-dot-${colour.toLowerCase()}">●</span>`
