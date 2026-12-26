import fs from 'node:fs'
import os from 'node:os'
import {createClient} from '../installer/src/tvheadend.js'

const toolsConfigFile = `${os.homedir()}/.config/freetvbox/tools.env`

const configFileValue = (name) => {
  if (!fs.existsSync(toolsConfigFile)) return undefined
  const lines = fs.readFileSync(toolsConfigFile, 'utf8').split('\n')
  return lines.filter((line) => line.startsWith(`${name}=`))
    .map((line) => line.slice(name.length + 1).trim())
    .at(-1)
}

const boxSetting = ({argument, name, example}) => {
  const value = argument || process.env[name] || configFileValue(name)
  if (value) return value
  console.error(`Set ${name} (for example ${name}=${example}), ` +
    `or add that line to ${toolsConfigFile}.`)
  process.exit(1)
}

const host = boxSetting({argument: process.argv[2], name: 'FREETVBOX_HOST',
  example: '192.168.1.50'})
const mac = boxSetting({argument: process.argv[3], name: 'FREETVBOX_MAC',
  example: '00:11:22:33:44:55'})

const main = async () => {
  const state = JSON.parse(fs.readFileSync(boxStateFile(mac), 'utf8'))
  const client = createClient({url: `http://${host}:9981`, username: 'admin',
    password: state.tvheadendPassword})
  const finished = (await client.call('dvr/entry/grid_finished?limit=500')).entries
  const upcoming = (await client.call('dvr/entry/grid_upcoming?limit=500')).entries
  console.log(JSON.stringify({
    finished: finished.length,
    imported: finished.filter((entry) => /fetch-import/.test(entry.comment || '')).length,
    upcoming: upcoming.map((entry) => ({title: entry.disp_title,
      start: new Date(entry.start * 1000).toISOString(), status: entry.status})),
    channels: (await client.call('channel/grid?limit=1000')).total,
    dlna: await friendlyName(host),
    freetvboxd: await freetvboxdVersion(host),
  }, null, 1))
}

const boxStateFile = (address) => `${os.homedir()}/.config/freetvbox/boxes/` +
  `${address.replace(/:/g, '-')}/box.json`

const friendlyName = (address) => fetch(`http://${address}:8200/rootDesc.xml`)
  .then((response) => response.text())
  .then((xml) => xml.match(/<friendlyName>(.*?)</)?.[1])
  .catch(() => null)

const freetvboxdVersion = (address) => fetch(`http://${address}:9990/status`)
  .then((response) => response.json())
  .then((status) => `${status.product} ${status.version}`)
  .catch(() => null)

await main()
