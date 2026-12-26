import {freetvboxdStatus} from './discover.js'
import {status} from './manage.js'

export const describeInstalledBox = async ({host, readFreetvboxd = freetvboxdStatus, readStatus = status}) => {
  const freetvboxd = await readFreetvboxd({host})
  if (!freetvboxd) return null
  const shown = await readStatus({host})
  return {
    message: `This box already runs Freetvbox ${freetvboxd.version || '(old version)'}. ` +
      'check is for a box in Service Mode.',
    rows: [
      ['Freetvbox', freetvboxd.version || '(old version)'],
      ['MAC address', freetvboxd.mac || 'unknown'],
      ['Tuners', String(freetvboxd.tuners?.length ?? 0)],
      ['TVHeadend', shown.tvheadend],
      ['Status page', `http://${host}:9990/status`],
    ],
  }
}
