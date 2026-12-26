export const buildElf = ({symbols, needed = [], versions = []}) => {
  const strings = stringTable([...needed, ...versions, ...symbols.map((symbol) => symbol.name)])
  const dynsym = Buffer.alloc(16 * (symbols.length + 1))
  const versym = Buffer.alloc(2 * (symbols.length + 1))
  symbols.forEach((symbol, index) => {
    const at = (index + 1) * 16
    dynsym.writeUInt32LE(strings.offsetOf(symbol.name), at)
    dynsym[at + 12] = ((symbol.weak ? 2 : 1) << 4) | 2
    dynsym.writeUInt16LE(symbol.defined ? 9 : 0, at + 14)
    const versionIndex = symbol.version ? versions.indexOf(symbol.version) + 2 : 1
    versym.writeUInt16LE(versionIndex, (index + 1) * 2)
  })
  const verdef = versionDefinitions({versions, strings})
  const dynamic = Buffer.alloc(8 * (needed.length + 1))
  needed.forEach((name, index) => {
    dynamic.writeUInt32LE(1, index * 8)
    dynamic.writeUInt32LE(strings.offsetOf(name), index * 8 + 4)
  })
  const bodies = [
    {type: 11, data: dynsym, link: 2},
    {type: 3, data: strings.bytes, link: 0},
    {type: 0x6fffffff, data: versym, link: 1},
    {type: 0x6ffffffd, data: verdef, link: 2},
    {type: 6, data: dynamic, link: 2},
  ]
  return assemble(bodies)
}

const stringTable = (names) => {
  const offsets = new Map()
  const parts = [Buffer.from([0])]
  let size = 1
  for (const name of new Set(names)) {
    offsets.set(name, size)
    const bytes = Buffer.from(`${name}\0`, 'latin1')
    parts.push(bytes)
    size += bytes.length
  }
  return {bytes: Buffer.concat(parts), offsetOf: (name) => offsets.get(name)}
}

const versionDefinitions = ({versions, strings}) => {
  const entries = versions.map((version, index) => {
    const entry = Buffer.alloc(28)
    entry.writeUInt16LE(1, 0)
    entry.writeUInt16LE(index + 2, 4)
    entry.writeUInt16LE(1, 6)
    entry.writeUInt32LE(20, 12)
    entry.writeUInt32LE(index === versions.length - 1 ? 0 : 28, 16)
    entry.writeUInt32LE(strings.offsetOf(version), 20)
    return entry
  })
  return Buffer.concat(entries)
}

const assemble = (bodies) => {
  const headerBytes = 52
  let offset = headerBytes
  const placed = bodies.map((body) => {
    const at = offset
    offset += body.data.length
    return {...body, offset: at}
  })
  const sectionsAt = offset
  const header = Buffer.alloc(headerBytes)
  header.writeUInt32BE(0x7f454c46, 0)
  header[4] = 1
  header[5] = 1
  header.writeUInt32LE(sectionsAt, 32)
  header.writeUInt16LE(40, 46)
  header.writeUInt16LE(placed.length + 1, 48)
  const sections = Buffer.alloc(40 * (placed.length + 1))
  placed.forEach((body, index) => {
    const at = (index + 1) * 40
    sections.writeUInt32LE(body.type, at + 4)
    sections.writeUInt32LE(body.offset, at + 16)
    sections.writeUInt32LE(body.data.length, at + 20)
    sections.writeUInt32LE(body.link, at + 24)
  })
  return Buffer.concat([header, ...placed.map((body) => body.data), sections])
}
