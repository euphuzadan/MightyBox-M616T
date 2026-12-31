import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import {saveReleaseSource} from '../src/install.js'
import {DEFAULT_UPDATE_SOURCE, UPDATE_SOURCE_FILE} from '../src/kit-source.js'

const keyPair = () => {
  const {privateKey, publicKey} = crypto.generateKeyPairSync('ed25519')
  return {privateKey, hex: publicKey.export({format: 'der', type: 'spki'}).subarray(12).toString('hex')}
}
const ours = keyPair()
const theirs = keyPair()

const shellOf = (onBox = '') => {
  const uploads = []
  const commands = []
  return {
    uploads,
    commands,
    run: async (command) => {
      commands.push(command)
      return {code: 0, output: command.includes(UPDATE_SOURCE_FILE) ? onBox : ''}
    },
    upload: async ({data, path}) => uploads.push({path, text: data.toString()}),
  }
}

const releasesSignedBy = ({privateKey}) => async (url) => {
  const manifest = '{"version": "1.2.3"}'
  const text = url.endsWith('.sig')
    ? crypto.sign(null, Buffer.from(manifest), privateKey).toString('hex') : manifest
  return {ok: true, status: 200, text: async () => text}
}

const savedBy = async ({source, env = {}, onBox, fetchImpl = releasesSignedBy(ours)}) => {
  const shell = shellOf(onBox)
  const said = []
  const chosen = await saveReleaseSource({shell, source, env, fetchImpl, updateKeyHex: ours.hex,
    ui: {info: (text) => said.push(text)}})
  return {chosen, uploads: shell.uploads, commands: shell.commands, said}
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

test('the source of another maker on the box makes way for the default source', async () => {
  const offline = async () => { throw new Error('offline') }
  for (const fetchImpl of [releasesSignedBy(theirs), offline]) {
    const {chosen, uploads, commands, said} = await savedBy({fetchImpl,
      onBox: 'https://github.com/example/freetvbox/releases\n'})
    assert.equal(chosen, DEFAULT_UPDATE_SOURCE)
    assert.equal(uploads[0].text, `${DEFAULT_UPDATE_SOURCE}\n`)
    assert.ok(commands.some((command) => /rm -rf \S+\/update\/previous/.test(command)))
    assert.match(said[0], /came from https:\/\/github\.com\/example\/freetvbox\/releases\./)
  }
})

test('a source that was asked for stays, whoever signs its releases', async () => {
  const {chosen, said} = await savedBy({source: 'http://lan.example/releases',
    fetchImpl: releasesSignedBy(theirs)})
  assert.equal(chosen, 'http://lan.example/releases')
  assert.deepEqual(said, [])
})

test('a saved upstream URL cannot redirect MightyBox updates', async () => {
  const {chosen} = await savedBy({onBox: 'https://github.com/furey/freetvbox/releases/'})
  assert.equal(chosen, 'https://github.com/euphuzadan/MightyBox-M616T/releases')
})
