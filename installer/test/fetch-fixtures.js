import {channelIndex} from '../src/fetch-channels.js'

export const SERVICES = [
  {uuid: 's-ten-sd', sid: 1, dvb_servicetype: 1, channel: ['c-ten']},
  {uuid: 's-ten-hd', sid: 2, dvb_servicetype: 25, channel: ['c-ten-hd']},
  {uuid: 's-ten-hd2', sid: 3, dvb_servicetype: 25, channel: ['c-ten-hd2']},
  {uuid: 's-ten-plus', sid: 4, dvb_servicetype: 25, channel: ['c-ten-plus']},
  {uuid: 's-nine-hd', sid: 10, dvb_servicetype: 25, channel: ['c-nine-hd']},
  {uuid: 's-nine-sd', sid: 11, dvb_servicetype: 1, channel: ['c-nine-sd']},
  {uuid: 's-nine-hd90', sid: 12, dvb_servicetype: 25, channel: ['c-nine-hd90']},
  {uuid: 's-seven', sid: 20, dvb_servicetype: 25, channel: ['c-seven']},
  {uuid: 's-seven70', sid: 21, dvb_servicetype: 25, channel: ['c-seven70']},
]

export const CHANNELS = [
  {uuid: 'c-ten', name: '10', number: 1, services: ['s-ten-sd']},
  {uuid: 'c-ten-hd', name: '10 HD', number: 10, services: ['s-ten-hd']},
  {uuid: 'c-ten-hd2', name: '10 HD', number: 15, services: ['s-ten-hd2']},
  {uuid: 'c-ten-plus', name: '10 HD +1', number: 14, services: ['s-ten-plus']},
  {uuid: 'c-nine-hd', name: '9HD Sydney', number: 9, services: ['s-nine-hd']},
  {uuid: 'c-nine-sd', name: 'Channel 9 Sydney', number: 91, services: ['s-nine-sd']},
  {uuid: 'c-nine-hd90', name: '9HD Sydney', number: 90, services: ['s-nine-hd90']},
  {uuid: 'c-seven', name: '7 Sydney', number: 7, services: ['s-seven']},
  {uuid: 'c-seven70', name: '7 Sydney', number: 70, services: ['s-seven70']},
]

export const DVB = [
  {lcn: 1, sid: 1}, {lcn: 10, sid: 2}, {lcn: 15, sid: 3}, {lcn: 14, sid: 4},
  {lcn: 9, sid: 11}, {lcn: 91, sid: 10}, {lcn: 90, sid: 12}, {lcn: 7, sid: 20}, {lcn: 70, sid: 21},
]

export const index = () => channelIndex({channels: CHANNELS, services: SERVICES, dvb: DVB})

export const context = (extra = {}) => ({
  index: index(),
  guideTitles: new Map(),
  uriPrefixes: new Map([
    ['c-ten', 'crid://crid://sydney.ten.ten.au/'],
    ['c-nine-hd90', 'crid://crid://nine.com.au/'],
  ]),
  dvrConfig: 'config-default',
  rules: [],
  ...extra,
})

export const recordingRow = (overrides = {}) => ({
  channelId: '10111111', channelName: '10 HD', channelNumber: 1, diskId: 12,
  name: 'Example Show', episodeTitle: 'Episode 6', seriesNumber: '3', episodeNumber: '6',
  startDate: 1771490000000, endDate: 1771494550000, description: 'Synthetic row.',
  programCRID: '11111E2222', seriesCRID: '11111', seriesLinkId: '0011111100333333',
  pendingDelete: false, ...overrides,
})

export const seriesTag = (overrides = {}) => ({
  id: '0011111100333333', name: 'Example Show', priority: 1, leadTime: 120000, lagTime: 600000,
  episodesToKeep: 0, channelId: '10111111', channelName: '10 HD', channelNumber: 1, ...overrides,
})
