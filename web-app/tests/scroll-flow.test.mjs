import {test, before, after} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync, spawn} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, freePort, startMock, startWebApp, waitFor} from './programs.mjs'

const repo = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..')
const CHROME = process.env.CHROME_BIN ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
const SCROLLED_TO = 500
const children = []
let work
let socket
let nextId = 0
const pending = new Map()

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const start = (command, args, env = {}) => {
  children.push(spawn(command, args, {env: {...process.env, ...env}, stdio: 'ignore'}))
}

const send = (method, params = {}) => new Promise((resolve) => {
  const id = ++nextId
  pending.set(id, resolve)
  socket.send(JSON.stringify({id, method, params}))
})

const evaluate = async (expression) => {
  const {result} = await send('Runtime.evaluate', {expression, returnByValue: true})
  return result.result.value
}

const settledBottom = async () => {
  const measure = () => evaluate('document.documentElement.scrollHeight - innerHeight')
  let bottom = await measure()
  for (let steady = 0, tries = 0; steady < 5 && tries < 50; tries++) {
    await new Promise((resolve) => setTimeout(resolve, 100))
    const now = await measure()
    steady = now === bottom ? steady + 1 : 0
    bottom = now
  }
  return bottom
}

const until = async (expression) => {
  for (let attempt = 0; attempt < 60; attempt++) {
    if (await evaluate(expression)) return true
    await sleep(100)
  }
  return false
}

const connectToPage = async (debugPort) => {
  const listing = await waitFor(`http://127.0.0.1:${debugPort}/json/list`, 60000)
  const pages = await listing.json()
  socket = new WebSocket(pages.find(({type}) => type === 'page').webSocketDebuggerUrl)
  socket.onmessage = ({data}) => {
    const message = JSON.parse(data)
    pending.get(message.id)?.(message)
  }
  await new Promise((resolve) => { socket.onopen = resolve })
}

before(async () => {
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'scroll-flow-'))
  const mock = await startMock({env: {MOCK_LIBRARY: 'large'}, readyMs: 60000})
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  const token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--recordings-root', path.join(work, 'root'), '--lengths-file', path.join(work, 'lengths.txt'),
    '--tvheadend-port', String(tvheadendPort), '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  const webPort = web.port
  const debugPort = await freePort()
  start(CHROME, ['--headless=new', '--use-mock-keychain', '--password-store=basic',
    `--user-data-dir=${path.join(work, 'chrome')}`, `--remote-debugging-port=${debugPort}`,
    '--window-size=420,800', '--no-first-run', 'about:blank'])
  await connectToPage(debugPort)
  await send('Network.setCookie', {name: 'ftb_token', value: token, url: `http://127.0.0.1:${webPort}/`})
  await send('Page.navigate', {url: `http://127.0.0.1:${webPort}/#recordings`})
})

after(() => {
  socket?.close()
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

test('Back to Recordings restores its scroll position after a tab press opened Guide at the top',
  {skip: !fs.existsSync(CHROME) && 'Chrome.app is not installed'}, async () => {
  assert.ok(await until(`document.documentElement.scrollHeight > ${SCROLLED_TO + 700}`))
  await evaluate(`window.scrollTo(0, ${SCROLLED_TO})`)
  assert.ok(await until(`scrollY === ${SCROLLED_TO}`))
  await evaluate(`document.querySelector('#tabs a[data-view="guide"]').click()`)
  assert.ok(await until(`document.body.dataset.view === 'guide' && scrollY === 0`))
  await evaluate('history.back()')
  assert.ok(await until(`document.body.dataset.view === 'recordings'`))
  assert.ok(await until(`Math.abs(scrollY - ${SCROLLED_TO}) < 2`), 'Recordings position restored')
  assert.ok(await evaluate('Boolean(history.state?.entryKey)'))
})

test('Back from a Settings page returns to its group at its scroll position',
  {skip: !fs.existsSync(CHROME) && 'Chrome.app is not installed'}, async () => {
  await send('Emulation.setDeviceMetricsOverride', {width: 420, height: 360, deviceScaleFactor: 1,
    mobile: false})
  await evaluate(`location.hash = '#settings/system'`)
  assert.ok(await until(`document.querySelector('#view-settings').dataset.page === 'system'`))
  assert.ok(await until(`document.documentElement.scrollHeight > innerHeight + 40`))
  const bottom = await settledBottom()
  await evaluate(`window.scrollTo(0, ${bottom})`)
  assert.ok(await until(`Math.abs(scrollY - ${bottom}) < 2`))
  await evaluate(`document.querySelector('#settings-group a[data-page="about"]').click()`)
  assert.ok(await until(`document.querySelector('#view-settings').dataset.page === 'about'`))
  assert.ok(await until(`scrollY === 0`))
  assert.ok(await evaluate(`document.querySelector('#about').checkVisibility()`))
  const entries = await evaluate('history.length')
  await evaluate(`document.querySelector('#settings-back').click()`)
  assert.ok(await until(`document.querySelector('#view-settings').dataset.page === 'system'`))
  assert.ok(await until(`Math.abs(scrollY - ${bottom}) < 2`), 'System group position restored')
  assert.equal(await evaluate('location.hash'), '#settings/system')
  assert.equal(await evaluate('history.length'), entries)
  await send('Emulation.clearDeviceMetricsOverride')
})

test('An old Status address opens the moved page, and Back goes to its parent',
  {skip: !fs.existsSync(CHROME) && 'Chrome.app is not installed'}, async () => {
  const address = await evaluate('location.origin')
  await send('Page.navigate', {url: `${address}/?direct=1#status/developer-access`})
  assert.ok(await until(
    `document.querySelector('#view-settings')?.dataset.page === 'ssh-access'`))
  assert.equal(await evaluate('location.hash'), '#settings/ssh-access')
  assert.ok(await evaluate(`document.querySelector('#ssh-access').checkVisibility()`))
  assert.ok(await evaluate(`!document.querySelector('#device').checkVisibility()`))
  await evaluate(`document.querySelector('#settings-back').click()`)
  assert.ok(await until(`document.querySelector('#view-settings').dataset.page === 'developer'`))
  assert.equal(await evaluate('location.hash'), '#settings/developer')
})
