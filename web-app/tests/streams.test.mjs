import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import './vue-runtime.mjs'
import {streamReasons} from '../../tools/stream-reasons.mjs'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

globalThis.document = {getElementById: () => null, querySelectorAll: () => [],
  createElement: () => ({content: {}})}

const {batchesOf, canAdd, initialsOf, itemText, lastCheckText, movedTo, stateText, summaryOf,
  toneOf} = await import('../web/streams.js')
const {addressOf, parentAddress, routeOf} = await import('../web/settings-routes.js')

const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-streams-'))
const children = []
const POSTS = ['check', 'add', 'try', 'change', 'delete', 'order', 'recheck', 'logo']
let base = ''
let token = ''
let freetvboxd = ''

const headers = () => ({'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1',
  'Content-Type': 'application/json'})
const call = (method, route, body, extra = {}) => fetch(`${base}/api/v1/${route}`, {method,
  headers: {...headers(), ...extra}, body: body === undefined ? undefined : JSON.stringify(body)})
const calls = async () => (await (await fetch(`${freetvboxd}/mock/control`)).json()).calls

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  freetvboxd = `http://127.0.0.1:${mock.freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work, '--recordings-root', work,
    '--tvheadend-port', String(mock.tvheadendPort), '--freetvboxd-port',
    String(mock.freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('the list comes from the box', async () => {
  const {streams} = await (await call('GET', 'streams')).json()
  assert.deepEqual(streams.map(({number}) => number), [900, 901, 902, 800, 801])
})

test('a change needs POST, a paired device and the app header', async () => {
  const before = (await calls()).length
  for (const route of POSTS) {
    const read = await call('GET', `streams/${route}`)
    assert.ok([400, 405].includes(read.status), `GET ${route} gives ${read.status}`)
    assert.equal((await call('PUT', `streams/${route}`, {})).status, 405, `PUT ${route}`)
    const unpaired = await fetch(`${base}/api/v1/streams/${route}`, {method: 'POST', body: '{}'})
    assert.equal(unpaired.status, 401, `no token: ${route}`)
    const forged = await fetch(`${base}/api/v1/streams/${route}`, {method: 'POST', body: '{}',
      headers: {Cookie: `ftb_token=${token}`}})
    assert.equal(forged.status, 403, `no app header: ${route}`)
  }
  assert.equal((await calls()).length, before)
})

test('each change goes to the box as it is', async () => {
  const added = await (await call('POST', 'streams/add', {streams: [{name: 'New',
    address: 'https://new.example/live', radio: true}]})).json()
  assert.equal(added.added.length, 1)
  assert.equal((await calls()).at(-1).path, '/streams/add')
  const refused = await call('POST', 'streams/check', {address: 'file:///etc/passwd'})
  assert.equal(refused.status, 400)
  assert.match((await refused.json()).error, /starts with http/)
  assert.equal((await call('POST', 'streams/other', {})).status, 404)
  assert.equal((await call('GET', 'streamsx')).status, 404)
})

test('a logo can be larger than other requests, up to its own limit', async () => {
  const id = 'stream-00000000000000a0'
  const picture = 'A'.repeat(100 * 1024)
  assert.equal((await call('POST', 'streams/logo', {id, picture})).status, 200)
  assert.equal(JSON.parse((await calls()).at(-1).body).picture.length, picture.length)
  const huge = await call('POST', 'streams/logo', {id, picture: 'A'.repeat(200 * 1024)})
    .catch(() => null)
  assert.ok(!huge || huge.status === 413)
  const shown = await call('GET', `streams/logo?id=${id}&v=7`)
  assert.equal(shown.headers.get('content-type'), 'image/png')
  assert.equal(shown.headers.get('x-content-type-options'), 'nosniff')
  for (const bad of ['', '?id=stream-1', '?id=../../etc/passwd', '?id=stream-00000000000000a0/..',
    '?x=1&id=stream-00000000000000a0']) {
    const status = (await call('GET', `streams/logo${bad}`)).status
    assert.ok(bad.endsWith('/..') ? [200, 400].includes(status) : status === 400, bad)
  }
})

test('an address at home and a stream in the list cannot be ticked', () => {
  assert.equal(canAdd({state: 'silent', refusal: 'address_refused'}), false)
  assert.equal(canAdd({state: 'known', refusal: ''}), false)
  for (const state of ['plays', 'silent', 'checking']) assert.ok(canAdd({state, refusal: ''}))
  assert.ok(canAdd({state: 'silent', refusal: 'no_response'}))
  assert.equal(canAdd({state: 'silent', refusal: 'address_too_long'}), false)
})

test('the words for each result', () => {
  assert.equal(itemText({state: 'silent', reason: 'Access refused', radio: false}),
    'TV · Access refused')
  assert.equal(itemText({state: 'silent', reason: 'No response', radio: true}),
    'Radio · No response')
  assert.equal(itemText({state: 'plays', radio: true}), 'Radio · Plays')
})

test('the table of reasons is whole', () => {
  const rows = streamReasons()
  const table = fs.readFileSync(new URL('../../freetvboxd/own_stream_reasons.h', import.meta.url),
    'utf8')
  assert.equal(rows.length, table.match(/^ {2}\{"/gm).length)
  for (const {refusal, text, brief} of rows) assert.ok(text && brief.length <= 32, refusal)
})

test('the web app keeps no reasons of its own', () => {
  const source = fs.readFileSync(new URL('../web/streams.js', import.meta.url), 'utf8')
  for (const {text, brief} of streamReasons()) {
    assert.ok(!source.includes(text) && !source.includes(`'${brief}'`), brief)
  }
})

test('the docs explain each message with the words of the box', () => {
  const page = fs.readFileSync(new URL('../../docs/your-streams.md', import.meta.url), 'utf8')
  const explained = [...page.matchAll(/^\| (.+?) +\| .+ \|$/gm)]
    .map(([, message]) => message.replaceAll('`', ''))
  for (const {text} of streamReasons()) assert.ok(explained.includes(text), text)
})

test('the state of a stream and its last check', () => {
  const now = new Date(2026, 11, 23, 18, 0)
  const at = (day, hour, minute) => new Date(2026, 11, day, hour, minute) / 1000
  const silent = {state: 'silent', checked_at: at(23, 17, 0), reason_short: 'No response', radio: true}
  assert.equal(stateText({...silent, silent_since: at(23, 15, 10)}, 12, now),
    'Not playing since 3:10pm')
  assert.equal(stateText({...silent, silent_since: at(22, 15, 10)}, 24, now),
    'Not playing since Yesterday 15:10')
  assert.equal(stateText({state: 'unchecked'}, 12, now), '')
  assert.equal(lastCheckText({state: 'plays', checked_at: at(23, 17, 32)}, 12), 'Plays · 5:32pm')
  assert.equal(lastCheckText(silent, 12), 'No response · 5:00pm')
  assert.equal(lastCheckText({state: 'unchecked', checked_at: 0}, 12), 'Not checked yet')
})

test('summary, letters and colour of a stream', () => {
  assert.equal(summaryOf([{radio: true}, {radio: true}, {radio: false}]), '2 radio, 1 TV')
  assert.equal(summaryOf([{radio: false}]), '1 TV')
  assert.equal(summaryOf([]), 'None')
  assert.deepEqual(['Harbour FM', 'Night Jazz Radio', 'Valley Community Radio', 'Radio', '3AW', '…']
    .map(initialsOf), ['H', 'NJ', 'V', 'R', '3', '?'])
  assert.equal(toneOf('stream-00000000000000a1'), 'blue')
})

test('a moved stream takes the place of the row it is dropped on', () => {
  const list = ['a', 'b', 'c'].map((id) => ({id}))
  const order = (id, before) => movedTo({list, id, before}).map((stream) => stream.id).join('')
  assert.equal(order('c', 1), 'acb')
  assert.equal(order('a', 2), 'bca')
  assert.equal(order('b', 1), 'abc')
})

test('a large import goes in parts that fit one request', () => {
  const items = Array.from({length: 100}, (_, index) => ({name: 'é'.repeat(31), radio: true,
    address: `https://a.example/${'x'.repeat(900)}${index}`, state: 'plays'}))
  const batches = batchesOf(items)
  assert.equal(batches.flat().length, 100)
  for (const streams of batches) {
    assert.ok(Buffer.byteLength(JSON.stringify({streams})) <= 4096)
  }
})

test('the pages under Your streams have their own address and way back', () => {
  const list = routeOf('#settings/streams')
  assert.equal(list.page.key, 'streams')
  assert.equal(parentAddress(list), '#settings/channels')
  const add = routeOf('#settings/streams/add')
  assert.equal(add.sub, 'add')
  assert.equal(addressOf(add), '#settings/streams/add')
  assert.equal(parentAddress(add), '#settings/streams')
  assert.equal(routeOf('#settings/about/x').address, '#settings')
})
