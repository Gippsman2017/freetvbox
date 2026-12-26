const ECC_PER_BLOCK = [0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26]
const BLOCKS = [0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5]
const MAX_VERSION = 10
const FORMAT_BITS_MEDIUM = 0
const PENALTY_RUN = 3
const PENALTY_BOX = 3
const PENALTY_FINDER = 40
const PENALTY_BALANCE = 10

export const qrModules = (text) => {
  const bytes = [...new TextEncoder().encode(text)]
  const version = smallestVersion(bytes.length)
  const grid = newGrid(version)
  drawFunctionPatterns(grid)
  drawCodewords(grid, withErrorCorrection(version, dataCodewords(version, bytes)))
  const mask = bestMask(grid)
  applyMask(grid, mask)
  drawFormatBits(grid, mask)
  return grid.modules
}

const smallestVersion = (length) => {
  for (let version = 1; version <= MAX_VERSION; version++) {
    if (dataBitsFor(version, length) <= dataCodewordCount(version) * 8) return version
  }
  throw new Error('Text too long for a QR code')
}

const dataBitsFor = (version, length) => 4 + countBits(version) + length * 8

const countBits = (version) => (version < 10 ? 8 : 16)

const dataCodewords = (version, bytes) => {
  const bits = []
  const push = (value, length) => {
    for (let i = length - 1; i >= 0; i--) bits.push((value >>> i) & 1)
  }
  push(0b0100, 4)
  push(bytes.length, countBits(version))
  bytes.forEach((byte) => push(byte, 8))
  const capacity = dataCodewordCount(version) * 8
  push(0, Math.min(4, capacity - bits.length))
  push(0, (8 - (bits.length % 8)) % 8)
  for (let pad = 0xec; bits.length < capacity; pad ^= 0xec ^ 0x11) push(pad, 8)
  return Array.from({length: bits.length / 8},
    (_, i) => bits.slice(i * 8, i * 8 + 8).reduce((byte, bit) => (byte << 1) | bit, 0))
}

const withErrorCorrection = (version, data) => {
  const blockCount = BLOCKS[version]
  const eccLength = ECC_PER_BLOCK[version]
  const rawCodewords = Math.floor(rawDataModules(version) / 8)
  const shortBlocks = blockCount - (rawCodewords % blockCount)
  const shortLength = Math.floor(rawCodewords / blockCount)
  const divisor = reedSolomonDivisor(eccLength)
  const blocks = []
  for (let i = 0, at = 0; i < blockCount; i++) {
    const dataLength = shortLength - eccLength + (i < shortBlocks ? 0 : 1)
    const block = data.slice(at, at + dataLength)
    at += dataLength
    const ecc = reedSolomonRemainder(block, divisor)
    if (i < shortBlocks) block.push(0)
    blocks.push([...block, ...ecc])
  }
  const result = []
  for (let i = 0; i < blocks[0].length; i++) {
    blocks.forEach((block, j) => {
      if (i !== shortLength - eccLength || j >= shortBlocks) result.push(block[i])
    })
  }
  return result
}

const dataCodewordCount = (version) =>
  Math.floor(rawDataModules(version) / 8) - ECC_PER_BLOCK[version] * BLOCKS[version]

const rawDataModules = (version) => {
  const alignment = Math.floor(version / 7) + 2
  const alignmentModules = version >= 2 ? (25 * alignment - 10) * alignment - 55 : 0
  const versionModules = version >= 7 ? 36 : 0
  return (16 * version + 128) * version + 64 - alignmentModules - versionModules
}

const newGrid = (version) => {
  const size = version * 4 + 17
  const square = () => Array.from({length: size}, () => Array(size).fill(false))
  return {version, size, modules: square(), reserved: square()}
}

const drawFunctionPatterns = (grid) => {
  const {size} = grid
  for (let i = 0; i < size; i++) {
    setFunction(grid, 6, i, i % 2 === 0)
    setFunction(grid, i, 6, i % 2 === 0)
  }
  drawFinder(grid, 3, 3)
  drawFinder(grid, size - 4, 3)
  drawFinder(grid, 3, size - 4)
  const positions = alignmentPositions(grid.version)
  const last = positions.length - 1
  positions.forEach((x, i) => positions.forEach((y, j) => {
    const corner = (i === 0 && j === 0) || (i === 0 && j === last) || (i === last && j === 0)
    if (!corner) drawAlignment(grid, x, y)
  }))
  drawFormatBits(grid, 0)
  drawVersionBits(grid)
}

const drawFinder = (grid, x, y) => {
  for (let dy = -4; dy <= 4; dy++) {
    for (let dx = -4; dx <= 4; dx++) {
      const distance = Math.max(Math.abs(dx), Math.abs(dy))
      const inside = x + dx >= 0 && x + dx < grid.size && y + dy >= 0 && y + dy < grid.size
      if (inside) setFunction(grid, x + dx, y + dy, distance !== 2 && distance !== 4)
    }
  }
}

const drawAlignment = (grid, x, y) => {
  for (let dy = -2; dy <= 2; dy++) {
    for (let dx = -2; dx <= 2; dx++) {
      setFunction(grid, x + dx, y + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1)
    }
  }
}

const alignmentPositions = (version) => {
  if (version === 1) return []
  const count = Math.floor(version / 7) + 2
  const step = Math.ceil((version * 4 + 4) / (count * 2 - 2)) * 2
  const positions = [6]
  for (let i = count - 1, at = version * 4 + 10; i >= 1; i--, at -= step) positions[i] = at
  return positions
}

const drawFormatBits = (grid, mask) => {
  const {size} = grid
  const data = (FORMAT_BITS_MEDIUM << 3) | mask
  let remainder = data
  for (let i = 0; i < 10; i++) remainder = (remainder << 1) ^ ((remainder >>> 9) * 0x537)
  const bits = ((data << 10) | remainder) ^ 0x5412
  const bit = (i) => ((bits >>> i) & 1) === 1
  for (let i = 0; i <= 5; i++) setFunction(grid, 8, i, bit(i))
  setFunction(grid, 8, 7, bit(6))
  setFunction(grid, 8, 8, bit(7))
  setFunction(grid, 7, 8, bit(8))
  for (let i = 9; i < 15; i++) setFunction(grid, 14 - i, 8, bit(i))
  for (let i = 0; i < 8; i++) setFunction(grid, size - 1 - i, 8, bit(i))
  for (let i = 8; i < 15; i++) setFunction(grid, 8, size - 15 + i, bit(i))
  setFunction(grid, 8, size - 8, true)
}

const drawVersionBits = (grid) => {
  if (grid.version < 7) return
  let remainder = grid.version
  for (let i = 0; i < 12; i++) remainder = (remainder << 1) ^ ((remainder >>> 11) * 0x1f25)
  const bits = (grid.version << 12) | remainder
  for (let i = 0; i < 18; i++) {
    const dark = ((bits >>> i) & 1) === 1
    const a = grid.size - 11 + (i % 3)
    const b = Math.floor(i / 3)
    setFunction(grid, a, b, dark)
    setFunction(grid, b, a, dark)
  }
}

const setFunction = (grid, x, y, dark) => {
  grid.modules[y][x] = dark
  grid.reserved[y][x] = true
}

const drawCodewords = (grid, codewords) => {
  const {size} = grid
  let i = 0
  for (let right = size - 1; right >= 1; right -= 2) {
    if (right === 6) right = 5
    for (let step = 0; step < size; step++) {
      for (let j = 0; j < 2; j++) {
        const x = right - j
        const upward = ((right + 1) & 2) === 0
        const y = upward ? size - 1 - step : step
        if (grid.reserved[y][x] || i >= codewords.length * 8) continue
        grid.modules[y][x] = ((codewords[i >>> 3] >>> (7 - (i & 7))) & 1) === 1
        i++
      }
    }
  }
}

const MASKS = [
  (x, y) => (x + y) % 2 === 0,
  (x, y) => y % 2 === 0,
  (x) => x % 3 === 0,
  (x, y) => (x + y) % 3 === 0,
  (x, y) => (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0,
  (x, y) => ((x * y) % 2) + ((x * y) % 3) === 0,
  (x, y) => (((x * y) % 2) + ((x * y) % 3)) % 2 === 0,
  (x, y) => (((x + y) % 2) + ((x * y) % 3)) % 2 === 0,
]

const bestMask = (grid) => {
  let best = 0
  let lowest = Infinity
  MASKS.forEach((_, mask) => {
    applyMask(grid, mask)
    drawFormatBits(grid, mask)
    const score = penalty(grid)
    if (score < lowest) [best, lowest] = [mask, score]
    applyMask(grid, mask)
  })
  return best
}

const applyMask = (grid, mask) => {
  for (let y = 0; y < grid.size; y++) {
    for (let x = 0; x < grid.size; x++) {
      if (!grid.reserved[y][x] && MASKS[mask](x, y)) grid.modules[y][x] = !grid.modules[y][x]
    }
  }
}

const penalty = (grid) => {
  const {size, modules} = grid
  const rows = modules
  const columns = modules.map((_, x) => modules.map((row) => row[x]))
  let score = [...rows, ...columns].reduce((sum, line) => sum + linePenalty(line, size), 0)
  for (let y = 0; y < size - 1; y++) {
    for (let x = 0; x < size - 1; x++) {
      const dark = modules[y][x]
      const same = dark === modules[y][x + 1] && dark === modules[y + 1][x] &&
        dark === modules[y + 1][x + 1]
      if (same) score += PENALTY_BOX
    }
  }
  const darkCount = modules.flat().filter(Boolean).length
  const total = size * size
  const balance = Math.ceil(Math.abs(darkCount * 20 - total * 10) / total) - 1
  return score + balance * PENALTY_BALANCE
}

const linePenalty = (line, size) => {
  let score = 0
  let runDark = false
  let runLength = 0
  const history = Array(7).fill(0)
  line.forEach((dark) => {
    if (dark === runDark) {
      runLength++
      if (runLength === 5) score += PENALTY_RUN
      else if (runLength > 5) score++
      return
    }
    addRun(history, runLength, size)
    if (!runDark) score += finderLikeRuns(history) * PENALTY_FINDER
    runDark = dark
    runLength = 1
  })
  if (runDark) {
    addRun(history, runLength, size)
    runLength = 0
  }
  addRun(history, runLength + size, size)
  return score + finderLikeRuns(history) * PENALTY_FINDER
}

const addRun = (history, length, size) => {
  history.unshift(history[0] === 0 ? length + size : length)
  history.pop()
}

const finderLikeRuns = (history) => {
  const n = history[1]
  const core = n > 0 && history[2] === n && history[3] === n * 3 && history[4] === n &&
    history[5] === n
  return (core && history[0] >= n * 4 && history[6] >= n ? 1 : 0) +
    (core && history[6] >= n * 4 && history[0] >= n ? 1 : 0)
}

const reedSolomonDivisor = (degree) => {
  const result = Array(degree).fill(0)
  result[degree - 1] = 1
  let root = 1
  for (let i = 0; i < degree; i++) {
    for (let j = 0; j < degree; j++) {
      result[j] = fieldMultiply(result[j], root)
      if (j + 1 < degree) result[j] ^= result[j + 1]
    }
    root = fieldMultiply(root, 0x02)
  }
  return result
}

const reedSolomonRemainder = (data, divisor) => {
  const result = Array(divisor.length).fill(0)
  data.forEach((byte) => {
    const factor = byte ^ result.shift()
    result.push(0)
    divisor.forEach((coefficient, i) => { result[i] ^= fieldMultiply(coefficient, factor) })
  })
  return result
}

const fieldMultiply = (x, y) => {
  let z = 0
  for (let i = 7; i >= 0; i--) {
    z = (z << 1) ^ ((z >>> 7) * 0x11d)
    z ^= ((y >>> i) & 1) * x
  }
  return z
}
