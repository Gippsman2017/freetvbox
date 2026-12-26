const SURF_SHOW = {
  id: 2721,
  title: 'Big Wave Season',
  description: 'Local champions and one fearless rookie chase the biggest swell of the winter, '
    + 'with the best rides from dawn to dusk.',
}

const cString = (text) => JSON.stringify(text)

export const withSurfShow = (source) => {
  const entry = new RegExp(`(\\{1, ${SURF_SHOW.id}, \\d+, \\d+, )"[^"]*",\\n(?:\\s+"[^"]*"\\n?)+,?`)
  if (!entry.test(source)) throw new Error('guide-samples.h changed: update the surf show hook')
  return source.replace(entry, `$1${cString(SURF_SHOW.title)},\n    ${cString(SURF_SHOW.description)},`)
}
