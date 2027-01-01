import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {registerHooks} from 'node:module'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath, pathToFileURL} from 'node:url'
import {seen} from './pretend-electron.mjs'
import {calls} from './pretend-controller.mjs'

const here = path.dirname(fileURLToPath(import.meta.url))
const source = path.join(here, '..', 'src')
const read = (name) => fs.readFileSync(path.join(source, name), 'utf8')
const rendererText = read('renderer/app.js')

const home = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-ipc-'))
const original = path.join(home, 'state')
const originalLogs = path.join(original, 'logs')
const login = path.join(original, 'boxes', '02-00-00-00-00-52', 'box.json')
const saved = JSON.stringify({mac: '02:00:00:00:00:52', rootPassword: 'test-only'})
fs.mkdirSync(path.dirname(login), {recursive: true})
fs.writeFileSync(login, saved)
fs.mkdirSync(originalLogs)
// More than the run log's retention limit, so shared log rotation would delete files.
const names = Array.from({length: 21}, (_, i) => `2026-01-01-0000${String(i).padStart(2, '0')}-app.log`)
for (const name of names) fs.writeFileSync(path.join(originalLogs, name), name)
process.env.FREETVBOX_FAKE_BOX = '1'
process.env.FREETVBOX_HOME = original
process.env.FREETVBOX_USER_DATA = path.join(home, 'user-data')
const simulator = path.join(process.env.FREETVBOX_USER_DATA, 'simulator-state')
fs.mkdirSync(process.env.FREETVBOX_USER_DATA)
globalThis.APP_VERSION = '1.0.0'
Object.defineProperty(process, 'versions', {value: {...process.versions, electron: '44.0.0'}})

const PRETEND = {electron: 'pretend-electron.mjs', './controller.js': 'pretend-controller.mjs',
  '../../installer/src/stray-errors.js': 'pretend-stray-errors.mjs'}
registerHooks({resolve: (specifier, context, next) => PRETEND[specifier] &&
  context.parentURL === pathToFileURL(path.join(source, 'main.js')).href
  ? {url: pathToFileURL(path.join(here, PRETEND[specifier])).href, shortCircuit: true}
  : next(specifier, context)})
await import('../src/main.js')
await new Promise((resolve) => setTimeout(resolve, 50))

const page = {senderFrame: {url: pathToFileURL(path.join(source, 'renderer/index.html')).href}}

const bridge = await (async () => {
  const exposed = {}
  const electron = {
    contextBridge: {exposeInMainWorld: (_name, api) => Object.assign(exposed, api)},
    ipcRenderer: {on: () => {}, removeListener: () => {}, invoke: async (channel, ...args) => {
      const handler = seen.handlers.get(channel)
      if (!handler) throw new Error(`main.js has no handler for ${channel}`)
      return handler(page, ...structuredClone(args))
    }}
  }
  new Function('require', read('preload.cjs'))(() => electron)
  return exposed
})()

const splitAtTop = (text) => {
  const parts = ['']
  let depth = 0
  for (const letter of text) {
    if ('([{'.includes(letter)) depth += 1
    if (')]}'.includes(letter)) depth -= 1
    if (letter === ',' && depth === 0) parts.push('')
    else parts[parts.length - 1] += letter
  }
  return parts.map((part) => part.trim()).filter(Boolean)
}

const insideOf = (text) => {
  let depth = 0
  for (const [at, letter] of [...text].entries()) {
    if ('([{'.includes(letter)) depth += 1
    if (')]}'.includes(letter)) depth -= 1
    if (depth === 0) return text.slice(1, at)
  }
  throw new Error(`No end of ${text.slice(0, 60)}`)
}

const fieldsOf = (argument) => {
  assert.ok(argument.startsWith('{'), `an argument that is no object: ${argument}`)
  return splitAtTop(insideOf(argument)).map((part) => {
    const name = /^(\w+)\s*(:|$)/.exec(part)?.[1]
    assert.ok(name, `a field with no fixed name: ${part}`)
    return name
  })
}

const callsIn = (text) => [...text.matchAll(/\bbridge\.(?!onRunEvent)(\w+)\(/g)].map(({1: method, 0: found, index}) => {
  const [argument] = splitAtTop(insideOf(text.slice(index + found.length - 1)))
  return {method, fields: argument ? fieldsOf(argument) : []}
})

const VALUES = {host: '192.0.2.7', address: '192.0.2.8', mac: '02:00:00:00:00:07',
  macs: ['02:00:00:00:00:08'], isReachable: true, mayAsk: true, action: 'erase-drive', keep: false,
  answers: {source: 'fresh'}, level: 'b', typed: 'erase anyway', isCarryingOn: true, withoutTv: true, checkAgain: true,
  id: 7, answer: 'again', hasResult: true, name: 'drive', screen: 'progress', choice: 'keep'}

after(() => {
  fs.rmSync(home, {recursive: true, force: true})
  setImmediate(() => process.exit())
})

const NOT_FOR_THE_CONTROLLER = ['openLink', 'note']

test('simulation isolates log rotation and installer credentials from the original state', async () => {
  const {STATE_ROOT, knownBoxes} = await import('../../installer/src/state.js')
  assert.equal(STATE_ROOT, simulator)
  assert.deepEqual(await knownBoxes(), [])
  const info = await bridge.appInfo()
  assert.equal(info.fake, true)
  const userHome = os.homedir()
  const expected = process.platform !== 'win32' && simulator.startsWith(`${userHome}/`)
    ? simulator.replace(userHome, '~') : simulator
  assert.equal(info.folder, expected)
  assert.deepEqual(fs.readdirSync(originalLogs).sort(), names)
  for (const name of names) assert.equal(fs.readFileSync(path.join(originalLogs, name), 'utf8'), name)
  assert.equal(fs.readFileSync(login, 'utf8'), saved)
})

test('every call of the window has a way through the preload to main.js', () => {
  const sent = [...new Set(callsIn(rendererText).map(({method}) => method))]
  assert.ok(sent.length > 20, `${sent.length} calls`)
  assert.deepEqual(sent.filter((method) => typeof bridge[method] !== 'function'), [])
  assert.equal(rendererText.match(/\.freetvbox\b/g).length, 1, 'only one name for the bridge')
})

test('every field that the window sends reaches the controller with its value', async () => {
  const checked = new Set()
  for (const {method, fields} of callsIn(rendererText)) {
    if (!fields.length || NOT_FOR_THE_CONTROLLER.includes(method)) continue
    const unknown = fields.filter((field) => !(field in VALUES))
    assert.deepEqual(unknown, [], `${method}: give each new field a value in this test`)
    const sent = Object.fromEntries(fields.map((field) => [field, VALUES[field]]))
    calls.length = 0
    await bridge[method](sent)
    assert.equal(calls.length, 1, method)
    const [{args}] = calls
    for (const field of fields) {
      assert.deepEqual(args[field], sent[field], `${method} drops or changes "${field}"`)
      checked.add(field)
    }
  }
  assert.ok(checked.has('typed') && checked.has('checkAgain') && checked.has('answer'))
})

test('a link name opens its page, and a note reaches the log', async () => {
  const names = [...rendererText.matchAll(/openLink\(\{name: '(\w+)'\}\)/g)].map(([, name]) => name)
  for (const name of names) assert.deepEqual(await bridge.openLink({name}), {}, name)
  assert.equal(seen.opened.length, names.length)
  await bridge.note({screen: 'progress'})
  await bridge.note({action: 'choose', choice: 'keep'})
  const folder = path.join(simulator, 'logs')
  const log = fs.readdirSync(folder).map((name) => fs.readFileSync(path.join(folder, name), 'utf8')).join('')
  assert.match(log, /screen progress/)
  assert.match(log, /chose choose keep/)
})
