export const readDynamicSymbols = async (readRange) => {
  const header = parseHeader(await readRange(0, ELF32_HEADER_BYTES))
  const sections = parseSections(
    await readRange(header.sectionsAt, header.sectionCount * header.sectionBytes), header)
  const symbolTable = sections.find((section) => section.type === SHT_DYNSYM)
  if (!symbolTable) throw new Error('The file has no dynamic symbol table.')
  const strings = sections[symbolTable.link]
  const [symbolBytes, stringBytes] = [
    await readRange(symbolTable.offset, symbolTable.size),
    await readRange(strings.offset, strings.size)]
  const versionNames = await readVersionNames({sections, readRange, stringBytes})
  const versionIndexes = await readVersionIndexes({sections, readRange})
  const symbols = parseSymbols({symbolBytes, stringBytes, versionIndexes, versionNames})
  const dynamic = sections.find((section) => section.type === SHT_DYNAMIC)
  const needed = dynamic
    ? parseNeeded({bytes: await readRange(dynamic.offset, dynamic.size), stringBytes})
    : []
  return {needed, symbols, bytesRead: symbolBytes.length + stringBytes.length}
}

export const definedSymbols = ({symbols}) => {
  const defined = new Map()
  for (const symbol of symbols.filter((entry) => entry.defined)) {
    const versions = defined.get(symbol.name) || new Set()
    if (symbol.version) versions.add(symbol.version)
    defined.set(symbol.name, versions)
  }
  return defined
}

export const requiredImports = ({symbols}) => symbols
  .filter((symbol) => !symbol.defined && symbol.name && !symbol.weak)
  .map(({name, version}) => ({name, version}))

export const fileRangeReader = (handle) => async (offset, length) => {
  const buffer = Buffer.alloc(length)
  const {bytesRead} = await handle.read(buffer, 0, length, offset)
  if (bytesRead !== length) throw new Error(`Short read at ${offset} (${bytesRead} of ${length}).`)
  return buffer
}

const ELF32_HEADER_BYTES = 52
const SHT_DYNAMIC = 6
const SHT_DYNSYM = 11
const SHT_GNU_VERDEF = 0x6ffffffd
const SHT_GNU_VERNEED = 0x6ffffffe
const SHT_GNU_VERSYM = 0x6fffffff
const DT_NEEDED = 1
const STB_WEAK = 2
const VERSION_HIDDEN = 0x8000

const parseHeader = (bytes) => {
  if (bytes.readUInt32BE(0) !== 0x7f454c46) throw new Error('The file is not an ELF file.')
  if (bytes[4] !== 1 || bytes[5] !== 1) {
    throw new Error('The file is not a 32-bit little-endian ELF file.')
  }
  return {
    sectionsAt: bytes.readUInt32LE(32),
    sectionBytes: bytes.readUInt16LE(46),
    sectionCount: bytes.readUInt16LE(48),
  }
}

const parseSections = (bytes, {sectionCount, sectionBytes}) =>
  Array.from({length: sectionCount}, (_, index) => {
    const at = index * sectionBytes
    return {
      type: bytes.readUInt32LE(at + 4),
      offset: bytes.readUInt32LE(at + 16),
      size: bytes.readUInt32LE(at + 20),
      link: bytes.readUInt32LE(at + 24),
    }
  })

const readVersionIndexes = async ({sections, readRange}) => {
  const table = sections.find((section) => section.type === SHT_GNU_VERSYM)
  if (!table) return null
  const bytes = await readRange(table.offset, table.size)
  return Array.from({length: bytes.length / 2}, (_, index) => bytes.readUInt16LE(index * 2))
}

const readVersionNames = async ({sections, readRange, stringBytes}) => {
  const names = new Map()
  const definitions = sections.find((section) => section.type === SHT_GNU_VERDEF)
  if (definitions) {
    walkDefinitions(await readRange(definitions.offset, definitions.size), stringBytes, names)
  }
  const needs = sections.find((section) => section.type === SHT_GNU_VERNEED)
  if (needs) walkNeeds(await readRange(needs.offset, needs.size), stringBytes, names)
  return names
}

const walkDefinitions = (bytes, stringBytes, names) => {
  for (let at = 0; at < bytes.length;) {
    const index = bytes.readUInt16LE(at + 4)
    const auxAt = at + bytes.readUInt32LE(at + 12)
    names.set(index, stringAt(stringBytes, bytes.readUInt32LE(auxAt)))
    const next = bytes.readUInt32LE(at + 16)
    if (!next) break
    at += next
  }
}

const walkNeeds = (bytes, stringBytes, names) => {
  for (let at = 0; at < bytes.length;) {
    const count = bytes.readUInt16LE(at + 2)
    let auxAt = at + bytes.readUInt32LE(at + 8)
    for (let entry = 0; entry < count; entry++) {
      names.set(bytes.readUInt16LE(auxAt + 6), stringAt(stringBytes, bytes.readUInt32LE(auxAt + 8)))
      auxAt += bytes.readUInt32LE(auxAt + 12)
    }
    const next = bytes.readUInt32LE(at + 12)
    if (!next) break
    at += next
  }
}

const parseSymbols = ({symbolBytes, stringBytes, versionIndexes, versionNames}) =>
  Array.from({length: symbolBytes.length / 16}, (_, index) => {
    const at = index * 16
    const versionIndex = (versionIndexes?.[index] ?? 0) & ~VERSION_HIDDEN
    return {
      name: stringAt(stringBytes, symbolBytes.readUInt32LE(at)),
      defined: symbolBytes.readUInt16LE(at + 14) !== 0,
      weak: symbolBytes[at + 12] >> 4 === STB_WEAK,
      version: versionIndex > 1 ? versionNames.get(versionIndex) || null : null,
    }
  }).slice(1)

const parseNeeded = ({bytes, stringBytes}) => {
  const needed = []
  for (let at = 0; at + 8 <= bytes.length; at += 8) {
    const tag = bytes.readUInt32LE(at)
    if (tag === 0) break
    if (tag === DT_NEEDED) needed.push(stringAt(stringBytes, bytes.readUInt32LE(at + 4)))
  }
  return needed
}

const stringAt = (bytes, offset) => {
  const end = bytes.indexOf(0, offset)
  return bytes.toString('latin1', offset, end < 0 ? bytes.length : end)
}
