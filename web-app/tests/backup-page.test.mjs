import {test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'
import {goodBackup} from '../../installer/test/backup-fixtures.js'

globalThis.document = {getElementById: () => null, querySelectorAll: () => [],
  createElement: () => ({content: {}})}

const {readBackupFile, restoreBackup} = await import('../web/backup.js')

const file = (backup) => {
  const text = JSON.stringify(backup)
  return {name: 'freetvbox-backup-2026-12-21.json', size: text.length, text: async () => text}
}

test('a chosen backup gives its name and date', async () => {
  const {name, savedAt} = await readBackupFile(file(goodBackup()))
  assert.equal(name, 'freetvbox-backup-2026-12-21.json')
  assert.equal(savedAt, 1797900000)
})

test('a file with no date is refused before the Restore sheet opens', async () => {
  for (const savedAt of [undefined, null, 0, -5, 1.5, '1797900000']) {
    await assert.rejects(readBackupFile(file({...goodBackup(), saved_at: savedAt})),
      /^Error: That file is not a Freetvbox backup\.$/, String(savedAt))
  }
})

test('a restore of many series is waited for, and not called unreachable after 10 seconds', async () => {
  const realTimeout = AbortSignal.timeout
  const limits = {}
  AbortSignal.timeout = (limit) => Object.assign(new AbortController().signal, {limit})
  globalThis.fetch = async (url, {signal}) => {
    limits[url.replace('/api/v1/', '')] = signal.limit
    return Response.json(url.endsWith('settings-lock') ? {on: false} : {restored: true})
  }
  try {
    await restoreBackup({text: JSON.stringify(goodBackup())})
  } finally {
    AbortSignal.timeout = realTimeout
  }
  assert.ok(limits['backup/restore'] >= 2 * 60 * 1000, String(limits['backup/restore']))
})
