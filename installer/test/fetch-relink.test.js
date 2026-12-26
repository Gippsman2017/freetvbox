import {test} from 'node:test'
import assert from 'node:assert/strict'
import {relinkEntries, recoverHeldFiles, RELINK_HOLD_DIR, TVHEADEND_ROOT_ON_HOST}
  from '../src/fetch-recordings.js'

const FILENAME = '/recordings/Imported/Show.ts'
const HOST_PATH = `${TVHEADEND_ROOT_ON_HOST}${FILENAME}`
const HELD = `${RELINK_HOLD_DIR}/old`

const fakeBox = ({files = [HOST_PATH], sidecars = {}} = {}) => {
  const disk = new Set(files)
  const texts = new Map(Object.entries(sidecars))
  const log = []
  const quoted = (command) => [...command.matchAll(/'([^']*)'/g)].map((match) => match[1])
  const shell = {
    upload: async ({data, path}) => {
      log.push(`write ${path}`)
      texts.set(path, data.toString())
    },
    run: async (command) => {
      if (command.includes('echo HELD')) {
        if (!disk.has(HOST_PATH) || disk.has(HELD)) return {code: 1, output: ''}
        disk.delete(HOST_PATH)
        disk.add(HELD)
        log.push('hold')
        return {code: 0, output: 'HELD'}
      }
      if (command.includes('echo BACK')) {
        const target = quoted(command).at(-1)
        const source = command.match(/mv (\S+) '/)[1]
        if (!disk.has(target) && disk.has(source)) {
          disk.delete(source)
          disk.add(target)
          log.push('put back')
        }
        return {code: 0, output: disk.has(target) ? 'BACK' : ''}
      }
      if (command.startsWith('ls ')) return {code: 0, output: [...texts.keys()].join('\n')}
      if (command.startsWith('cat ')) return {code: 0, output: texts.get(command.slice(4)) || ''}
      if (command.startsWith('rm -f ')) {
        texts.delete(command.slice(6))
        log.push('forget')
      }
      return {code: 0, output: ''}
    },
  }
  const entries = []
  const client = {
    call: async (path, fields) => {
      if (path === 'idnode/delete') {
        log.push(`delete ${fields.uuid} with file ${disk.has(HOST_PATH) ? 'present' : 'away'}`)
        return {}
      }
      if (path === 'dvr/entry/create') {
        log.push(`create on ${fields.conf.channel || 'no channel'}`)
        entries.push({filename: fields.conf.files[0].filename})
        return {uuid: 'new'}
      }
      if (path.startsWith('dvr/entry/grid_finished')) return {entries}
      return {}
    },
  }
  return {shell, client, log, disk}
}

const change = {
  action: 'recreate',
  entry: {uuid: 'old', filename: FILENAME, comment: 'fetch-import 12 record1', start: 1, stop: 2,
    filesize: 9, channelname: '10 HD', playposition: 5},
  recording: {title: 'Show', diskId: '12', record: 'record1', channel: '10 HD'},
  link: {channel: {uuid: 'c-ten', name: '10'}, uri: 'crid://x/1', episodeDisp: 'Episode 1'},
}

test('moves the file out of TVHeadend storage before it deletes the old entry', async () => {
  const box = fakeBox()
  const [result] = await relinkEntries({...box, plan: [change]})
  assert.equal(result.outcome, 'recreated')
  assert.deepEqual(box.log, [`write ${HELD}.json`, 'hold', 'delete old with file away', 'put back',
    'create on c-ten', 'forget'])
  assert.deepEqual([...box.disk], [HOST_PATH])
})

test('puts a held file back and recreates its entry after a broken run', async () => {
  const conf = {channel: 'c-ten', channelname: '10', files: [{filename: FILENAME}]}
  const box = fakeBox({files: [HELD],
    sidecars: {[`${HELD}.json`]: JSON.stringify({hostPath: HOST_PATH, conf})}})
  assert.equal(await recoverHeldFiles(box), 1)
  assert.deepEqual(box.log, ['put back', 'create on c-ten', 'forget'])
  assert.deepEqual([...box.disk], [HOST_PATH])
  assert.equal(await recoverHeldFiles(box), 0)
})

test('leaves a missing file alone', async () => {
  const box = fakeBox({files: []})
  const [result] = await relinkEntries({...box, plan: [change]})
  assert.equal(result.outcome, 'file-not-found')
  assert.equal(box.log.some((line) => line.startsWith('delete')), false)
})
