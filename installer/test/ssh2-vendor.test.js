import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'

const read = (file) => fs.readFileSync(new URL(file, import.meta.url))

test('the bundled SSH library matches the recorded hashes', () => {
  const {files} = JSON.parse(read('../../tools/ssh2-vendor/expected.json'))
  for (const [name, expected] of Object.entries(files)) {
    const hash = crypto.createHash('sha256').update(read(`../vendor/ssh2/${name}`)).digest('hex')
    assert.equal(hash, expected, name)
  }
})
