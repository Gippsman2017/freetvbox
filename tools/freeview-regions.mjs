import {existsSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'

const API = 'https://fvau-api-prod.switch.tv/content/v1/channels/region'
const QUERY = '?limit=100&offset=0&related_entity_types=images&include_related=1' +
  '&expand_related=full'
const TARGET = 'freetvboxd/freeview_region_table.c'
const PAUSE_MS = 1000
const REGIONS = `nsw_sydney vic_melbourne qld_brisbane sa_adelaide wa_perth tas_hobart act_canberra
  nt_darwin nsw_broken_hill nsw_central_coast nsw_coffs_harbour nsw_griffith nsw_lismore
  nsw_newcastle nsw_orange_dubbo nsw_south_coast nsw_tamworth nsw_taree_port_macquarie
  nsw_wagga_wagga nsw_wollongong nt_regional_nt qld_cairns qld_gold_coast qld_mackay
  qld_rockhampton qld_sunshine_coast qld_toowoomba qld_townsville qld_wide_bay sa_riverland
  sa_south_east_sa sa_spencer_gulf tas_launceston vic_albury_wodonga vic_ballarat vic_bendigo
  vic_geelong vic_gippsland vic_mildura_sunraysia vic_shepparton wa_bunbury wa_albany wa_mandurah
  wa_regional_wa`.split(/\s+/)

const main = async ([folder]) => {
  if (!folder) throw new Error('Use: node tools/freeview-regions.mjs <folder for the lists>')
  mkdirSync(folder, {recursive: true})
  const regions = []
  for (const name of REGIONS) {
    regions.push({id: `region_${name}`, triplets: await tripletsOf({folder, name})})
  }
  writeFileSync(TARGET, tableSource(regions))
  console.log(`${TARGET}: ${regions.length} regions`)
}

const tripletsOf = async ({folder, name}) => {
  const file = join(folder, `region_${name}.json`)
  if (!existsSync(file)) writeFileSync(file, await download(name))
  const {data} = JSON.parse(readFileSync(file, 'utf8'))
  return [...new Set(data.map((channel) => channel.dvb_triplet.toUpperCase()))]
}

const download = async (name) => {
  await new Promise((done) => setTimeout(done, PAUSE_MS))
  const reply = await fetch(`${API}/region_${name}${QUERY}`)
  if (reply.status !== 200) throw new Error(`region_${name}: ${reply.status}`)
  return reply.text()
}

const tableSource = (regions) => {
  const masks = new Map()
  regions.forEach(({triplets}, index) => triplets.forEach((triplet) =>
    masks.set(triplet, (masks.get(triplet) ?? 0n) | 1n << BigInt(index))))
  const rows = [...masks].sort(([a], [b]) => a < b ? -1 : 1).map(serviceRow)
  return [
    '#include "freeview_regions.h"',
    '',
    `const int freeview_region_count = ${regions.length};`,
    'const char *const freeview_region_ids[] = {',
    ...regions.map(({id}) => `  "${id}",`),
    '};',
    '',
    `const int freeview_region_service_count = ${rows.length};`,
    'const struct freeview_region_service freeview_region_services[] = {',
    ...rows,
    '};',
    '',
  ].join('\n')
}

const serviceRow = ([triplet, mask]) => {
  const ids = triplet.split(':').map((part) => `0x${part.toLowerCase().padStart(4, '0')}`)
  return `  {{${ids.join(', ')}}, 0x${mask.toString(16)}ULL},`
}

await main(process.argv.slice(2))
