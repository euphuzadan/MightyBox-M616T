import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import {createRequire} from 'node:module'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp, waitForPorts} from './programs.mjs'

const repo = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..')
const PHONE = {width: 390, height: 844}
const DESKTOP = {width: 1280, height: 900}
const shots = process.env.STREAM_SHOTS
const PLAYLIST = ['#EXTM3U', '#EXTINF:-1,Harbour Community TV 2', 'https://tv.example/a.m3u8',
  '#EXTINF:-1,<img src=x onerror=alert(1)>', 'https://council.example/b.m3u8',
  '#EXTINF:-1,Bush Poetry Radio', 'https://poetry.example/live.mp3', '#EXTINF:-1,Surf Report 24',
  'https://surf.example/live.aac', '#EXTINF:-1,Old Movies 4K', 'https://movies.example/4k.m3u8',
  '#EXTINF:-1,Hills FM', 'https://hills.example/live.mp3', 'file:///etc/passwd'].join('\n')

const loadPlaywright = () => {
  for (const place of [process.env.PLAYWRIGHT_DIR, repo].filter(Boolean)) {
    try {
      return createRequire(path.join(place, 'package.json'))('playwright')
    } catch {}
  }
  return null
}

const playwright = loadPlaywright()
const skip = !playwright && 'Playwright is not installed (set PLAYWRIGHT_DIR)'
const children = []
let work
let browser
let full
let empty

const introAlreadyPlayed = () => {
  const now = new Date()
  const day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, '0'),
    String(now.getDate()).padStart(2, '0')].join('-')
  localStorage.setItem('freetvbox.introPlayedOn', day)
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const startBox = async (name, env) => {
  const mock = await startMock({readyMs: 60000, env})
  children.push(mock.child)
  const binary = await buildWebApp()
  const data = path.join(work, name)
  const token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--recordings-root', path.join(work, 'root'), '--tvheadend-port', String(mock.tvheadendPort),
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  const block = (id) => fetch(`http://127.0.0.1:${mock.freetvboxdPort}/streams/block`,
    {method: 'POST', body: JSON.stringify({id})})
  return {token, block, base: `http://127.0.0.1:${web.port}`,
    calls: async () => (await (await fetch(
      `http://127.0.0.1:${mock.freetvboxdPort}/mock/control`)).json()).calls}
}

const open = async (box, route, viewport = PHONE) => {
  const context = await browser.newContext({viewport, deviceScaleFactor: 2,
    isMobile: viewport === PHONE, hasTouch: true})
  await context.addCookies([{name: 'ftb_token', value: box.token, url: `${box.base}/`}])
  await context.addInitScript(introAlreadyPlayed)
  const page = await context.newPage()
  const problems = []
  page.on('pageerror', (error) => problems.push(error.message))
  page.on('dialog', (dialog) => problems.push(`dialog ${dialog.message()}`))
  await waitForPorts()
  await page.goto(`${box.base}/#${route}`)
  return {page, problems, close: () => context.close()}
}

const shot = async (page, name) => {
  if (shots) await page.screenshot({path: path.join(shots, `${name}.png`)})
}

const titled = (page, wanted) =>
  page.locator('#settings-title').filter({hasText: new RegExp(`^${wanted}$`)}).waitFor()

before(async () => {
  if (skip) return
  if (shots) fs.mkdirSync(shots, {recursive: true})
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'streams-view-'))
  full = await startBox('full', {})
  empty = await startBox('empty', {MOCK_STREAMS: 'none'})
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  if (work) fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

test('Channels links to Your streams, and an empty list says how to start', {skip}, async () => {
  const {page, problems, close} = await open(empty, 'settings/channels')
  const link = page.locator('.settings-links a[data-page="streams"]')
  await link.waitFor()
  assert.match(await link.textContent(), /Your streams\s*None/)
  await link.click()
  await page.getByText('No streams yet').waitFor()
  await shot(page, 'web-02-empty')
  await page.getByRole('link', {name: 'Add a stream'}).click()
  await page.getByText('From a file').waitFor()
  await titled(page, 'Add a stream')
  await shot(page, 'web-03-add')
  assert.deepEqual(problems, [])
  await close()
})

test('Check gives a name, and Add puts the stream in the list', {skip}, async () => {
  const {page, problems, close} = await open(empty, 'settings/streams/add')
  await page.route('**/streams/check', async (route) => {
    await new Promise((done) => setTimeout(done, 700))
    await route.continue()
  })
  await page.fill('#stream-address', 'https://harbourfm.example/listen')
  await page.getByRole('button', {name: 'Check'}).click()
  await page.getByText('Checking', {exact: true}).waitFor()
  await shot(page, 'web-04-checking')
  await page.getByText("This address doesn't play").waitFor()
  await shot(page, 'web-06-refused')
  await page.fill('#stream-address', 'https://harbourfm.example/live.mp3')
  assert.equal(await page.getByText("This address doesn't play").count(), 0)
  await page.getByRole('button', {name: 'Check'}).click()
  await page.getByText('This radio stream plays').waitFor()
  assert.equal(await page.inputValue('#stream-name'), 'Harbour FM')
  await shot(page, 'web-05-plays')
  await page.setInputFiles('input[aria-label="Logo picture"]',
    path.join(repo, 'web-app/web/icon-192.png'))
  await page.locator('.stream-logo.pictured img').waitFor()
  await page.getByRole('button', {name: 'Play on the TV'}).click()
  await page.getByText('Harbour FM is playing on the TV').waitFor()
  await page.getByRole('button', {name: 'Add to Radio'}).click()
  await page.locator('.stream-row').waitFor()
  await titled(page, 'Your streams')
  const paths = (await empty.calls()).map((one) => one.path)
  assert.ok(paths.includes('/streams/try') && paths.includes('/streams/logo'))
  assert.deepEqual(problems, [])
  await close()
})

test('a playlist file is checked first, and only the chosen streams are added', {skip},
  async () => {
    const {page, problems, close} = await open(empty, 'settings/streams/add')
    await page.setInputFiles('input[aria-label="Playlist file"]',
      {name: 'community.m3u', mimeType: 'audio/x-mpegurl', buffer: Buffer.from(PLAYLIST)})
    await page.getByText('Add 4 streams').waitFor()
    await titled(page, 'Add from a playlist')
    assert.equal(await page.locator('.stream-pick').count(), 6)
    assert.equal(await page.locator('.stream-pick img').count(), 0)
    await page.locator('.stream-pick').nth(4)
      .filter({hasText: /TV · This kind of video can't play/}).waitFor()
    await page.locator('.stream-pick').nth(5).filter({hasText: /Radio · No response/}).waitFor()
    await shot(page, 'web-07-playlist')
    await page.getByRole('button', {name: 'Select none'}).click()
    assert.ok(await page.getByRole('button', {name: 'Add 0 streams'}).isDisabled())
    await page.locator('.stream-pick').nth(2).click()
    await page.getByRole('button', {name: 'Add 1 stream', exact: true}).click()
    await page.getByText('Bush Poetry Radio').waitFor()
    await titled(page, 'Your streams')
    assert.deepEqual(problems, [])
    await close()
  })

test('a row with an address at home cannot be ticked, and never leaves the page', {skip},
  async () => {
    const {page, problems, close} = await open(empty, 'settings/streams/add')
    const text = ['#EXTM3U', '#EXTINF:-1,Router', 'http://192.168.1.1/x', '#EXTINF:-1,Coast FM',
      'https://coast.example/live.mp3'].join('\n')
    await page.setInputFiles('input[aria-label="Playlist file"]',
      {name: 'mixed.m3u', mimeType: 'audio/x-mpegurl', buffer: Buffer.from(text)})
    await page.getByText('Add 1 stream', {exact: true}).waitFor()
    const router = page.locator('.stream-pick').first()
    await page.getByText('Address at home').waitFor()
    assert.ok(await router.locator('input').isDisabled())
    await router.click({force: true})
    await shot(page, 'web-12-address-at-home')
    await page.getByRole('button', {name: 'Select none'}).click()
    await page.getByRole('button', {name: 'Select all'}).click()
    await page.getByRole('button', {name: 'Add 1 stream', exact: true}).click()
    await titled(page, 'Your streams')
    await page.getByText('Coast FM').waitFor()
    const added = (await empty.calls()).findLast((one) => one.path === '/streams/add')
    assert.deepEqual(JSON.parse(added.body).streams.map(({name}) => name), ['Coast FM'])
    assert.deepEqual(problems, [])
    await close()
  })

test('a blocked stream asks for the PIN before Delete and before a new address', {skip},
  async () => {
    const id = 'stream-00000000000000b1'
    await full.block(id)
    const {page, problems, close} = await open(full, `settings/streams/${id}`)
    await page.fill('#edit-address', 'https://council.example/other.m3u8')
    await page.getByRole('button', {name: 'Save'}).click()
    await page.locator('#pin-ask[open]').waitFor()
    await shot(page, 'web-13-blocked-pin')
    await page.locator('#pin-ask-cancel').click()
    await page.getByRole('button', {name: 'Delete', exact: true}).click()
    await page.locator('#confirm-action').click()
    await page.locator('#pin-ask[open]').waitFor()
    await page.fill('#pin-ask-pin', '9999')
    await page.getByText('Wrong PIN').waitFor()
    await page.locator('#pin-ask[open] #pin-ask-pin:not(:read-only)').waitFor()
    await page.fill('#pin-ask-pin', '1234')
    await page.locator('#pin-ask').waitFor({state: 'hidden'})
    await titled(page, 'Your streams')
    const list = await page.evaluate(() => fetch('/api/v1/streams').then((one) => one.json()))
    assert.ok(!list.streams.some((stream) => stream.id === id))
    assert.deepEqual(problems, [])
    await close()
  })

test('the grip changes the order and the numbers', {skip}, async () => {
  const {page, problems, close} = await open(full, 'settings/streams')
  await page.locator('.stream-row').first().waitFor()
  assert.match(await page.locator('.stream-row').nth(2).textContent(),
    /Valley Community Radio\s*902 · Not playing since 3:10pm/)
  await shot(page, 'web-08-list')
  const from = await page.locator('.stream-grip').nth(2).boundingBox()
  const to = await page.locator('.stream-grip').nth(1).boundingBox()
  await page.mouse.move(from.x + 20, from.y + 20)
  await page.mouse.down()
  await page.mouse.move(to.x + 20, to.y + 10, {steps: 6})
  await shot(page, 'web-09-drag')
  const saved = page.waitForResponse((answer) => answer.url().endsWith('/streams/order'))
  await page.mouse.up()
  await saved
  await page.getByText('901 · Not playing since 3:10pm').waitFor()
  const order = (await full.calls()).findLast((one) => one.path === '/streams/order')
  assert.deepEqual(JSON.parse(order.body), {radio: true, ids: ['stream-00000000000000a0',
    'stream-00000000000000a2', 'stream-00000000000000a1']})
  await page.locator('.stream-grip').nth(1).press('ArrowDown')
  await page.getByText('902 · Not playing since 3:10pm').waitFor()
  await page.getByRole('button', {name: 'TV 1'}).click()
  await page.getByText('Harbour Community TV').waitFor()
  assert.equal(await page.locator('.stream-row').count(), 1)
  assert.deepEqual(problems, [])
  await close()
})

test('a stream can be renamed, played and deleted', {skip}, async () => {
  const {page, problems, close} = await open(full, 'settings/streams')
  await page.getByText('Harbour FM').click()
  await page.locator('#edit-name').waitFor()
  await titled(page, 'Harbour FM')
  assert.equal(await page.textContent('#settings-back-label'), 'Your streams')
  await shot(page, 'web-10-edit')
  await page.fill('#edit-name', 'Harbour 2')
  await page.getByRole('button', {name: 'Save'}).click()
  await titled(page, 'Harbour 2')
  await page.getByRole('button', {name: 'Play on the TV'}).click()
  await page.getByText('Harbour 2 is playing on the TV').waitFor()
  await page.getByRole('button', {name: 'Delete'}).click()
  await page.getByText('Delete Harbour 2?').waitFor()
  await shot(page, 'web-11-delete')
  await page.locator('#confirm-action').click()
  await page.getByText('Night Jazz Radio').waitFor()
  await titled(page, 'Your streams')
  assert.equal(await page.locator('.stream-row').count(), 2)
  assert.deepEqual(problems, [])
  await close()
})

test('the name of a stream stays in the title when the status loads after it', {skip}, async () => {
  const {page, close} = await open(full, 'settings/streams/stream-00000000000000a1')
  await titled(page, 'Night Jazz Radio')
  const loaded = page.waitForResponse('**/api/v1/status')
  await page.evaluate(() => { location.hash = '#settings/streams' })
  await page.evaluate(() => { location.hash = '#settings/streams/stream-00000000000000a1' })
  await loaded
  await page.waitForTimeout(400)
  assert.equal(await page.textContent('#settings-title'), 'Night Jazz Radio')
  await close()
})

test('the pages fit a computer', {skip}, async () => {
  const {page, problems, close} = await open(full, 'settings/streams', DESKTOP)
  await page.locator('.stream-row').first().waitFor()
  await shot(page, 'web-20-list-desktop')
  await waitForPorts()
  await page.goto(`${full.base}/#settings/streams/add`)
  await page.getByText('From a file').waitFor()
  assert.ok(await page.locator('#settings-back').isVisible())
  await shot(page, 'web-21-add-desktop')
  await waitForPorts()
  await page.goto(`${full.base}/#settings/channels`)
  await page.locator('.settings-links a[data-page="streams"]').waitFor()
  await shot(page, 'web-22-channels-desktop')
  assert.deepEqual(problems, [])
  await close()
})
