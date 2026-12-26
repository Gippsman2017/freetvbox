const EDGE = 1.5
const OUTLINE = {from: -2.6, to: -0.4, colour: [78, 76, 84], share: 0.55}
const SPARK = {red: 215, green: 130}

const SMOKE_ENDS = {
  'crash-spin-3': [{
    area: [1608, 690, 126, 215],
    car: [[1600, 792], [1620, 799], [1640, 806], [1660, 815], [1672, 823], [1682, 831], [1690, 838],
      [1694, 846], [1694, 861], [1687, 869], [1681, 877], [1684, 886], [1687, 893], [1683, 900],
      [1674, 905], [1600, 905]],
    puffs: [[1598, 788, 21]], outline: true}],
  'crash-spin-4': [{
    area: [1640, 660, 126, 250],
    puffs: [[1764, 710, 25], [1738, 738, 24], [1765, 745, 36], [1722, 772, 21], [1722, 806, 25],
      [1760, 800, 40], [1719, 846, 22], [1732, 873, 21], [1755, 858, 32], [1764, 878, 27],
      [1748, 826, 22]],
    outline: true}],
  'crash-skid-1': [{
    area: [0, 830, 62, 98],
    puffs: [[30, 866, 15], [18, 886, 15], [50, 878, 17], [22, 907, 17], [48, 903, 24],
      [58, 916, 16]]}, {
    area: [0, 928, 30, 40],
    car: [[4, 938], [20, 926], [31, 922], [31, 970], [19, 968], [13, 957], [20, 951], [8, 948],
      [15, 943]], puffs: []}],
  'crash-skid-2': [{
    area: [482, 836, 76, 75], sparks: true,
    puffs: [[516, 862, 17], [512, 888, 14], [538, 850, 17], [540, 875, 26], [534, 896, 15],
      [555, 860, 24], [556, 890, 24], [540, 900, 15]]}, {
    area: [482, 911, 20, 14], puffs: [[501, 919, 5]]}],
  'crash-skid-3': [{
    area: [1054, 808, 52, 116], sparks: true,
    puffs: [[1086, 822, 18], [1100, 814, 20], [1078, 848, 15], [1082, 874, 17], [1090, 898, 17],
      [1100, 912, 14], [1104, 840, 26], [1106, 880, 28]]}],
}

const NEIGHBOUR_PARTS = {
  'crash-skid-2': [[1044, 690, 20, 54]],
  'crash-skid-3': [[1040, 744, 16, 256]],
  'crash-flip-3': [[1565, 895, 40, 25], [1592, 870, 8, 10]],
  'crash-flip-4': [[1590, 890, 14, 40], [1592, 940, 8, 10]],
}

export const endSmoke = (sheet, frame) => {
  const image = {...sheet, rgba: Buffer.from(sheet.rgba)}
  const parts = NEIGHBOUR_PARTS[frame] ?? []
  const ends = SMOKE_ENDS[frame] ?? []
  parts.forEach(part => clearArea(image, part))
  ends.forEach(end => endArea(image, end))
  return image
}

const clearArea = (image, [left, top, w, h]) => {
  for (let y = top; y < top + h; y++) {
    const from = (y * image.w + left) * 4
    image.rgba.fill(0, from, from + w * 4)
  }
}

const endArea = (image, {area: [left, top, w, h], puffs, car, sparks, outline}) => {
  for (let y = top; y < top + h; y++) {
    for (let x = left; x < left + w; x++) {
      const i = (y * image.w + x) * 4
      if (sparks && isSpark(image.rgba, i)) continue
      const puffReach = Math.min(...puffs.map(([cx, cy, r]) => Math.hypot(x - cx, y - cy) - r),
        Infinity)
      const carReach = car ? outsideBy(car, x, y) : Infinity
      const reach = Math.min(puffReach, carReach)
      const kept = Math.min(1, Math.max(0, 0.5 - reach / EDGE))
      image.rgba[i + 3] = Math.round(image.rgba[i + 3] * kept)
      if (outline && puffReach < carReach) drawOutline(image.rgba, i, puffReach)
    }
  }
}

const isSpark = (rgba, i) => rgba[i] > SPARK.red && rgba[i + 1] > SPARK.green &&
  rgba[i] - rgba[i + 2] > 40

const drawOutline = (rgba, i, reach) => {
  if (reach < OUTLINE.from || reach > OUTLINE.to) return
  for (let c = 0; c < 3; c++) {
    rgba[i + c] = Math.round(rgba[i + c] * (1 - OUTLINE.share) + OUTLINE.colour[c] * OUTLINE.share)
  }
}

const outsideBy = (corners, x, y) => {
  let nearest = Infinity
  let inside = false
  corners.forEach(([bx, by], i) => {
    const [ax, ay] = corners.at(i - 1)
    const [dx, dy] = [bx - ax, by - ay]
    const along = Math.min(1, Math.max(0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
    nearest = Math.min(nearest, Math.hypot(x - ax - along * dx, y - ay - along * dy))
    if (ay > y !== by > y && x < ax + (y - ay) * dx / dy) inside = !inside
  })
  return inside ? -nearest : nearest
}
