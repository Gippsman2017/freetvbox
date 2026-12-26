import {test} from 'node:test'
import assert from 'node:assert/strict'
import {saveReleaseSource} from '../src/install.js'
import {DEFAULT_UPDATE_SOURCE, UPDATE_SOURCE_FILE} from '../src/kit-source.js'

const shellOf = (onBox = '') => {
  const uploads = []
  return {
    uploads,
    run: async (command) => ({code: 0, output: command.includes(UPDATE_SOURCE_FILE) ? onBox : ''}),
    upload: async ({data, path}) => uploads.push({path, text: data.toString()}),
  }
}

const savedBy = async ({source, env = {}, onBox}) => {
  const shell = shellOf(onBox)
  const chosen = await saveReleaseSource({shell, source, env})
  return {chosen, uploads: shell.uploads}
}

test('the install writes the --update-source value to update.source on the box', async () => {
  const {chosen, uploads} = await savedBy({source: 'http://192.168.50.10:8080/releases/',
    env: {FREETVBOX_RELEASES: 'http://other.example/releases'}})
  assert.equal(chosen, 'http://192.168.50.10:8080/releases')
  assert.deepEqual(uploads, [{path: UPDATE_SOURCE_FILE,
    text: 'http://192.168.50.10:8080/releases\n'}])
})

test('FREETVBOX_RELEASES comes next, then the old value on the box', async () => {
  assert.equal((await savedBy({env: {FREETVBOX_RELEASES: 'http://lan.example/releases'},
    onBox: 'http://box.example/releases'})).chosen, 'http://lan.example/releases')
  assert.equal((await savedBy({onBox: 'http://box.example/releases\n'})).chosen,
    'http://box.example/releases')
})

test('with no source anywhere the default source is written', async () => {
  const {chosen, uploads} = await savedBy({})
  assert.equal(chosen, DEFAULT_UPDATE_SOURCE)
  assert.equal(uploads[0].text, `${DEFAULT_UPDATE_SOURCE}\n`)
})
