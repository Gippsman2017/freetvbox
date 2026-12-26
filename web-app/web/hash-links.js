export const followHashLinksInPage = ({onArrive, onSame = () => {}}) =>
  document.addEventListener('click', (event) => {
    const hash = samePageHashOf({event, link: event.target.closest?.('a'), location})
    if (hash === null) return
    event.preventDefault()
    if (hash === location.hash) return onSame(hash)
    const oldURL = location.href
    history.pushState(null, '', hash)
    onArrive(oldURL)
  })

export const samePageHashOf = ({event, link, location}) => {
  if (!link || !isPlainClick(event)) return null
  if (link.target || link.hasAttribute('download')) return null
  const href = link.getAttribute('href') ?? ''
  if (!href.startsWith('#') || href.length < 2) return null
  if (link.href !== `${location.origin}${location.pathname}${location.search}${href}`) return null
  return href
}

const isPlainClick = (event) => !event.defaultPrevented && event.button === 0 &&
  !event.metaKey && !event.ctrlKey && !event.shiftKey && !event.altKey
