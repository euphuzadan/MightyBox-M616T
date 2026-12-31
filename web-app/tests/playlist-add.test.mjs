import {beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import './vue-runtime.mjs'

const nodes = {}
const nodeOf = (id) => (nodes[id] ??= {classList: {toggle: () => {}}, dataset: {},
  querySelector: () => null, querySelectorAll: () => []})
globalThis.document = {getElementById: nodeOf, querySelector: () => null,
  querySelectorAll: () => [], createElement: () => ({content: {}})}
globalThis.location = {hash: ''}

const {addChosen, playlistStore} = await import('../web/streams.js')

const LIMIT = 100
let onBox

const add = (streams) => {
  const added = streams.slice(0, LIMIT - onBox.length)
  onBox.push(...added)
  return added.length
    ? Response.json({streams: onBox, limit: LIMIT, added: added.map(({address}) => address)})
    : Response.json({error: 'The list is full. Delete a stream first'}, {status: 409})
}

beforeEach(() => {
  onBox = []
  globalThis.fetch = async (_, {body}) => add(JSON.parse(body).streams)
})

const choose = (count) => {
  playlistStore.items = Array.from({length: count}, (_, index) => ({name: `Station ${index}`,
    address: `https://example.com/${'a'.repeat(60)}/${index}`, radio: true, state: 'plays',
    chosen: true, refusal: ''}))
}

test('all chosen streams are added', async () => {
  choose(60)
  await addChosen()
  assert.equal(nodes.toast.textContent, '60 streams added')
})

test('a list that gets full says how many streams were left out, and why', async () => {
  onBox = Array.from({length: 70}, (_, index) => ({name: 'Old', address: `old-${index}`}))
  choose(60)
  await addChosen()
  assert.equal(onBox.length, LIMIT)
  assert.equal(nodes.toast.textContent,
    '30 of 60 streams added. The list is full. Delete a stream first.')
})

test('one part that only partly fits says why too', async () => {
  onBox = Array.from({length: 97}, (_, index) => ({name: 'Old', address: `old-${index}`}))
  choose(5)
  await addChosen()
  assert.equal(nodes.toast.textContent,
    '3 of 5 streams added. The list is full. Delete a stream first.')
})

test('a lost connection part way does not show as done', async () => {
  let requests = 0
  const working = globalThis.fetch
  globalThis.fetch = async (...request) => {
    if (requests++) throw new TypeError('Load failed')
    return working(...request)
  }
  choose(60)
  await addChosen()
  assert.match(nodes.toast.textContent, /^\d+ of 60 streams added\. Can't reach MightyBox\.$/)
})
