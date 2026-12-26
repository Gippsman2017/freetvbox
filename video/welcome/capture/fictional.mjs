import {readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'

const ROOT = new URL('../../../', import.meta.url).pathname
const SAMPLE_NOW = 1796805120

export const CHANNELS = [
  {number: 1, name: 'Channel One', kind: 'general'},
  {number: 2, name: 'Harbour TV', kind: 'public'},
  {number: 3, name: 'Worldview', kind: 'world'},
  {number: 7, name: 'Metro', kind: 'general'},
  {number: 9, name: 'Metro HD', kind: 'general', hd: true},
  {number: 10, name: 'Channel One HD', kind: 'general', hd: true},
  {number: 11, name: 'Laugh Track', kind: 'comedy'},
  {number: 20, name: 'Harbour TV HD', kind: 'public', hd: true},
  {number: 22, name: 'Little Harbour', kind: 'kids'},
  {number: 30, name: 'Worldview HD', kind: 'world', hd: true},
  {number: 31, name: 'Worldview Two HD', kind: 'world', hd: true},
  {number: 72, name: 'Replay HD', kind: 'classic', hd: true},
  {number: 74, name: 'Roadhouse HD', kind: 'factual', hd: true},
  {number: 92, name: 'Gold Reel', kind: 'classic'},
]

const LINEUPS = {
  general: ['Evening News', 'Quiz Street', 'The Big Reno', 'Backyard Builders', 'Harbour Patrol',
    'Late News', 'Two Flatmates', 'Kitchen Rivals', 'The Long Weekend'],
  public: ['Garden Patch', 'Hard Questions', 'News at Seven', 'The Day Tonight', 'Coastline',
    'Country Roads', 'Night Sky', 'Late News', 'The Money Hour', 'Small Town Bakers'],
  world: ['World Report', 'Rail Journeys', 'Market Kitchens', 'The Mastermind Hour',
    'Island Escape', 'World Report Late', 'The Coast Road', 'Foreign Desk'],
  comedy: ['Two Flatmates', 'The Office Move', 'Shift Workers', 'Desk Duty', 'Late Laughs'],
  kids: ['Puddle Jumpers', 'Ranger Rosie', 'Sock Puppets', 'Tiny Builders', 'Wombat Street',
    'Space Pups', 'Clay Town', 'Bedtime Stories'],
  classic: ['Outback Vets', 'Country House Mysteries', 'The Old Shop', 'Weekend Auction',
    'Village Doctor', 'Rescue Crew'],
  factual: ['Highway Crew', 'Dashcam Diaries', 'Rescue Crew', 'The Fishing Show',
    'Truck Stop', 'Workshop Heroes'],
}

const DESCRIPTION = {
  'Evening News': 'Local, national and world news, with sport and the weather.',
  'News at Seven': 'The day\'s news, with sport and the weather.',
  'Late News': 'The late news, with sport and the weather.',
  'World Report': 'News from around the world.',
  'Garden Patch': 'Planting tips for the warmer months, and a visit to a seaside garden.',
  'The Big Reno': 'Four couples race to finish a guest bedroom before the judges arrive.',
  'Puddle Jumpers': 'The puddle jumpers build a raft and float it down the creek.',
}

const describe = (title) => DESCRIPTION[title] ?? `${title}: a made-up programme for this video.`

const sampleEvents = () => {
  const source = readFileSync(join(ROOT, 'ui/host/guide-samples.h'), 'utf8')
  const string = '(?:"(?:[^"\\\\]|\\\\.)*"\\s*)+'
  const pattern = new RegExp(`\\{(\\d+), (\\d+), (\\d+), (\\d+), ${string},\\s*${string},\\s*${string}, (\\d)\\}`, 'g')
  return [...source.matchAll(pattern)].map(([, channel, id, start, stop, series]) =>
    ({channel: Number(channel), id: Number(id), start: Number(start), stop: Number(stop), series: Number(series)}))
}

const fictionalEvents = () => {
  const counters = {}
  return sampleEvents().map((event) => {
    const {kind} = CHANNELS[event.channel]
    const index = counters[event.channel] = (counters[event.channel] ?? event.channel) + 1
    const lineup = LINEUPS[kind]
    const title = lineup[index % lineup.length]
    return {...event, title, subtitle: '', description: describe(title)}
  })
}

const cString = (value) => JSON.stringify(value)

const header = (events) => [
  '#ifndef FREETVBOX_GUIDE_SAMPLES_H',
  '#define FREETVBOX_GUIDE_SAMPLES_H',
  '#include <stdint.h>',
  'struct sample_event { int channel; uint32_t id; int64_t start; int64_t stop; const char *title;',
  '  const char *subtitle; const char *description; int series; };',
  'struct sample_channel { int number; const char *name; };',
  'static const struct sample_channel sample_channels[] = {',
  ...CHANNELS.map(({number, name}) => `  {${number}, ${cString(name)}},`),
  '};',
  'static const struct sample_event sample_events[] = {',
  ...events.map((e) => `  {${e.channel}, ${e.id}, ${e.start}, ${e.stop}, ${cString(e.title)}, ${cString(e.subtitle)}, `
    + `${cString(e.description)}, ${e.series}},`),
  '};',
  '#endif',
  '',
].join('\n')

const liveChannels = (events) => {
  const rows = CHANNELS.filter(({number}) => [2, 3, 7, 9, 10, 20, 22, 30, 72].includes(number)).map((channel) => {
    const index = CHANNELS.indexOf(channel)
    const own = events.filter((event) => event.channel === index)
    const now = own.find((event) => event.start <= SAMPLE_NOW && event.stop > SAMPLE_NOW)
    const next = now && own.find((event) => event.start >= now.stop)
    const definition = channel.hd ? 'UI_DEFINITION_HD' : 'UI_DEFINITION_SD'
    return `  {${channel.number}, ${cString(channel.name)}, ${cString(now ? `Now: ${now.title}` : '')}, `
      + `${cString(next ? `Next: ${next.title}` : '')}, "", ${definition}, ${now?.start ?? 0}, ${now?.stop ?? 0}, 0, "", 0},`
  })
  return ['static const struct ui_channel tour_live_channels[] = {', ...rows, '};', ''].join('\n')
}

const tourSource = () => {
  const host = readFileSync(join(ROOT, 'ui/host/host-main.c'), 'utf8')
  const tour = readFileSync(new URL('./tour.c', import.meta.url), 'utf8')
  const hook = '  ui_recordings_set_disk(907);\n'
  const mainStart = 'int main(int argc, char **argv) {\n'
  if (!host.includes(hook) || !host.includes(mainStart)) throw new Error('host-main.c changed: update the tour hooks')
  return host
    .replace(mainStart, `#include "tour-data.h"\n${tour}\n${mainStart}`)
    .replace(hook, `${hook}  if (getenv("FREETVBOX_WELCOME_TOUR")) return capture_welcome_tour(display, directory);\n`)
}

export const writeTour = (work) => {
  const events = fictionalEvents()
  writeFileSync(join(work, 'guide-samples.h'), header(events))
  writeFileSync(join(work, 'tour-data.h'), liveChannels(events))
  writeFileSync(join(work, 'host-tour.c'), tourSource())
}

if (import.meta.url === `file://${process.argv[1]}`) writeTour(process.argv[2])
