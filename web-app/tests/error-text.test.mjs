import {afterEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {FAILED, api, readableError} from '../web/dom.js'

const realFetch = globalThis.fetch
afterEach(() => { globalThis.fetch = realFetch })

const replyWith = (status, body) => {
  globalThis.fetch = async () => new Response(JSON.stringify(body), {status})
}

test('route usage text from the box never reaches the screen', async () => {
  replyWith(404, {error: 'Use GET, POST or DELETE /tvheadend-login, or POST /tvheadend-login/reset'})
  await assert.rejects(api('GET', 'tvheadend-login'), {message: FAILED, status: 404})
})

test('every kind of route text reads as the plain failure', () => {
  for (const text of ['Use PUT or DELETE', 'Use /power, /power/wake?tv=0|1',
    'Use ?channel=<uuid> or ?recording=<uuid>', 'Unknown API route', 'Not found', 'GET only',
    '', undefined]) {
    assert.equal(readableError(text), FAILED, String(text))
  }
})

test('plain messages for people stay as they are', () => {
  assert.equal(readableError('That code is not right'), 'That code is not right.')
  assert.equal(readableError('Use a game file type from the list, with a plain name'),
    'Use a game file type from the list, with a plain name.')
  assert.equal(readableError('Use the TV remote for volume control'),
    'Use the TV remote for volume control.')
})

test('a reply with no message reads as the plain failure', async () => {
  globalThis.fetch = async () => new Response('', {status: 500})
  await assert.rejects(api('POST', 'pair/start'), {message: FAILED, status: 500})
})
