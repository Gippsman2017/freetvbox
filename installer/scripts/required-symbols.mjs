import fs from 'node:fs/promises'
import path from 'node:path'
import {readDynamicSymbols, definedSymbols, fileRangeReader} from '../src/elf.js'
import {buildRequiredSymbols} from '../src/compat.js'

const LIBRARY_DIRECTORIES = [['lib', '/lib'], ['home/hybroad/lib', '/home/hybroad/lib']]
const DLSYM_CALL = /dlsym\(RTLD_(?:DEFAULT|NEXT),\s*"(\w+)"\)/g

const main = async () => {
  const [vendorRoot, outFile, ...binaryPaths] = process.argv.slice(2)
  if (!vendorRoot || !outFile || !binaryPaths.length) {
    console.error('Usage: required-symbols.mjs <vendor-harvest> <out.json> <binary>...')
    process.exit(64)
  }
  const binaries = await Promise.all(binaryPaths.map(readBinary))
  const libraries = await readLibraries({vendorRoot, names: binaries.flatMap((b) => b.needed)})
  const extraNames = (await Promise.all(binaryPaths.map(dlsymNames))).flat()
  const result = buildRequiredSymbols({binaries, libraries, extraNames})
  if (result.unresolved.length) {
    console.error(`Unresolved: ${result.unresolved.join(', ')}`)
    process.exit(1)
  }
  await fs.mkdir(path.dirname(outFile), {recursive: true})
  await fs.writeFile(outFile, `${JSON.stringify({libraries: result.libraries,
    needed: result.needed}, null, 1)}\n`)
  const counts = Object.entries(result.libraries).map(([library, names]) =>
    `${path.basename(library)} ${names.length}`)
  console.log(`required symbols: ${counts.join(', ')}`)
}

const readBinary = async (file) => ({name: path.basename(file), ...await readElf(file)})

const readLibraries = async ({vendorRoot, names}) => {
  const libraries = []
  for (const name of new Set(names)) {
    for (const [directory, boxDirectory] of LIBRARY_DIRECTORIES) {
      const file = path.join(vendorRoot, directory, name)
      if (!await exists(file)) continue
      const elf = await readElf(file)
      libraries.push({name, path: `${boxDirectory}/${name}`, defined: definedSymbols(elf)})
      break
    }
  }
  return libraries
}

const dlsymNames = async (binaryPath) => {
  const directory = path.dirname(binaryPath)
  const sources = (await fs.readdir(directory)).filter((name) => name.endsWith('.c'))
  const texts = await Promise.all(sources.map((name) => fs.readFile(path.join(directory, name), 'utf8')))
  const names = new Set(texts.flatMap((text) => [...text.matchAll(DLSYM_CALL)].map((match) => match[1])))
  return [...names].map((name) => ({binary: path.basename(binaryPath), name}))
}

const readElf = async (file) => {
  const handle = await fs.open(file)
  try {
    return await readDynamicSymbols(fileRangeReader(handle))
  } finally {
    await handle.close()
  }
}

const exists = (file) => fs.access(file).then(() => true, () => false)

main()
