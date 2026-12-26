import {readFileSync} from 'node:fs'

const source = readFileSync('ui/ui_settings.c', 'utf8')
const doc = readFileSync('docs/settings.md', 'utf8').toLowerCase()
const watchlistTitle = 'Watchlist channels'

const registeredTitles = () => {
  const start = source.indexOf('static const struct setting_group groups[')
  const end = source.indexOf('\n};', start)
  const rows = source.slice(start, end).matchAll(/^ {4}\{(UI_WATCHLIST_NAME " channels"|"[^"]+")/gm)
  return [...rows].map(([, title]) => title.startsWith('UI_') ? watchlistTitle : title.slice(1, -1))
}

const firstListTitles = () => {
  const count = Number(/#define ROOT_GROUP_COUNT (\d+)/.exec(source)[1])
  const start = source.indexOf('static const struct setting_group groups[')
  return [...source.slice(start).matchAll(/^ {2}\{"([^"]+)", LEVEL_/gm)]
    .slice(0, count).map(([, title]) => title.toLowerCase())
}

const sections = [...doc.matchAll(/^## (.+)$/gm)].map(([, title]) => title)
if (sections.join() !== firstListTitles().join()) {
  console.log(`FAIL settings doc: sections ${sections} are not the first list ${firstListTitles()}`)
  process.exit(1)
}
const titles = registeredTitles()
const undocumented = titles.filter((title) => !doc.includes(title.toLowerCase()))
if (titles.length < 40) {
  console.log(`FAIL settings doc: found only ${titles.length} rows in ui/ui_settings.c`)
  process.exit(1)
}
if (undocumented.length) {
  undocumented.forEach((title) => console.log(`FAIL settings doc: no entry for "${title}"`))
  process.exit(1)
}
console.log(`settings doc: ${titles.length} rows documented`)
