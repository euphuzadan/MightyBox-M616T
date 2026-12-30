import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'
import {isAnotherVersion, newestRelease} from '../src/another-version.js'

const {privateKey, publicKey} = crypto.generateKeyPairSync('ed25519')
const hexOf = (key) => key.export({format: 'der', type: 'spki'}).subarray(12).toString('hex')
const readKey = async () => hexOf(publicKey)
const answering = (text) => async (url) => ({ok: true, status: 200, text: async () =>
  url.endsWith('.sig') ? crypto.sign(null, Buffer.from(text), privateKey).toString('hex') : text})

test('a version that is not three plain numbers is another version', () => {
  for (const version of ['1.0.14-custom', '2.0.0-custom', 'custom', '1.0']) {
    assert.equal(isAnotherVersion({version}), true)
  }
  assert.equal(isAnotherVersion({version: '1.0.14'}), false)
  assert.equal(isAnotherVersion({version: null}), false)
})

test('a plain version above the newest release is another version', () => {
  assert.equal(isAnotherVersion({version: '2.0.0', newest: '1.0.14'}), true)
  assert.equal(isAnotherVersion({version: '1.0.14', newest: '1.0.14'}), false)
  assert.equal(isAnotherVersion({version: '2.0.0', newest: null}), false)
})

test('the newest release comes from a signed manifest, or is unknown', async () => {
  const good = answering('{"version": "1.0.14"}')
  const otherKey = async () => fs.readFileSync(new URL('../../boot-hook/update-key.pub',
    import.meta.url), 'utf8')
  const offline = async () => { throw new Error('offline') }
  assert.equal(await newestRelease({fetchImpl: good, readKey}), '1.0.14')
  assert.equal(await newestRelease({fetchImpl: good, readKey: otherKey}), null)
  assert.equal(await newestRelease({fetchImpl: answering('not a list'), readKey}), null)
  assert.equal(await newestRelease({fetchImpl: offline, readKey}), null)
})
