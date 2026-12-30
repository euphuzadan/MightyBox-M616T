import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import {createRequire} from 'node:module'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {emptyWords, streamChannels} from '../web/no-channels.js'
import {isScanning, scanPercent, scanWords} from '../web/scan-words.js'
import {buildWebApp, startMock, startWebApp, waitForPorts} from './programs.mjs'

const repo = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..')
const PHONE = {width: 390, height: 844}
const DESKTOP = {width: 1280, height: 900}
const shots = process.env.NO_CHANNEL_SHOTS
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
let box
let bare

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
  return {token, base: `http://127.0.0.1:${web.port}`,
    showScan: (query) => fetch(
      `http://127.0.0.1:${mock.freetvboxdPort}/mock/channel-scan?${query}`),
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

before(async () => {
  if (skip) return
  if (shots) fs.mkdirSync(shots, {recursive: true})
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'no-channels-'))
  box = await startBox('streams', {MOCK_CHANNELS: 'none'})
  bare = await startBox('bare', {MOCK_CHANNELS: 'none', MOCK_STREAMS: 'none'})
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  if (work) fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

const CHANNEL = {uuid: 'a', number: 7, name: '7'}
const STREAMS = [{id: 'stream-1', number: 800, name: 'Harbour', radio: false},
  {id: 'stream-2', number: 900, name: 'Harbour FM', radio: true}]

test('the words name the aerial only when the box has no aerial channels', () => {
  assert.match(emptyWords({guide: {channels: []}, kind: 'tv'}).detail, /connect an aerial.*work without one\./)
  assert.match(emptyWords({guide: {channels: []}, kind: 'radio'}).title, /radio stations from the aerial/)
  assert.equal(emptyWords({guide: {channels: [CHANNEL]}, kind: 'radio'}).detail, '')
})

test('a scan that runs has the words and the progress of the TV', () => {
  const steps = [
    [{stage: 'checking_frequencies', frequencies_checked: 0, frequencies_total: 0}, 'Checking frequencies', 0],
    [{stage: 'checking_frequencies', frequencies_checked: 16, frequencies_total: 32},
      'Checking frequencies: 16 of 32', 40],
    [{stage: 'scanning', muxes_scanned: 0, muxes_total: 0}, 'Reading channels', 80],
    [{stage: 'scanning', muxes_scanned: 5, muxes_total: 5}, 'Reading channels: 5 of 5', 95],
    [{stage: 'checking_frequencies', frequencies_checked: 1, frequencies_total: 6, muxes_total: 5},
      'Comparing signals: 1 of 6', 95],
    [{stage: 'adding_channels'}, 'Adding channels', 95],
    [{stage: 'scanning', stopping: true}, 'Stopping the scan', 80],
  ]
  for (const [scan, words, percent] of steps) {
    assert.deepEqual([scanWords(scan), scanPercent(scan)], [words, percent])
    assert.equal(emptyWords({guide: {channels: []}, kind: 'tv', scan}).title, 'Scanning for channels')
  }
  for (const stage of ['idle', 'done', 'failed']) assert.equal(isScanning({stage}), false)
  assert.equal(emptyWords({guide: {channels: []}, kind: 'tv', scan: {stage: 'done'}}).title, 'No TV channels')
})

test('streams stand in only for missing aerial channels, each on its own page', () => {
  const names = (channels, kind) => streamChannels({guide: {channels}, streams: STREAMS, kind}).map(({name}) => name)
  assert.deepEqual([names([], 'tv'), names([], 'radio')], [['Harbour'], ['Harbour FM']])
  assert.deepEqual(names([CHANNEL], 'tv'), [])
})

test('On now lists the TV streams of the person, and one tap plays it on the TV', {skip}, async () => {
  const {page, problems, close} = await open(box, 'on-now')
  await page.getByText('No TV channels', {exact: true}).waitFor()
  await page.getByText(/For TV, connect an aerial/).waitFor()
  assert.equal(await page.locator('#on-now-body .is-stream').count(), 2)
  await shot(page, 'web-on-now')
  await page.getByRole('button', {name: 'Watch Harbour Community TV on TV'}).click()
  await page.getByText('Harbour Community TV is playing on the TV').waitFor()
  assert.ok(JSON.stringify(await box.calls()).includes('stream-00000000000000b0'))
  assert.deepEqual(problems, [])
  await close()
})

test('Live radio lists the radio streams', {skip}, async () => {
  const {page, problems, close} = await open(box, 'live-radio')
  await page.getByText('Night Jazz Radio').waitFor()
  assert.equal(await page.locator('#radio-body .is-stream').count(), 3)
  await shot(page, 'web-live-radio')
  assert.deepEqual(problems, [])
  await close()
})

test('with no streams, On now and Guide say how to get channels and what works', {skip}, async () => {
  for (const [route, name] of [['on-now', 'web-on-now-bare'], ['guide', 'web-guide']]) {
    const {page, problems, close} = await open(bare, route, route === 'guide' ? DESKTOP : PHONE)
    await page.locator(`#view-${route} .empty`).getByText(/For TV.*work without one/).waitFor()
    assert.equal(await page.locator('.is-stream').count(), 0)
    await shot(page, name)
    assert.deepEqual(problems, [])
    await close()
  }
})

test('On now and Guide show a scan while it runs, then the words from before', {skip}, async () => {
  for (const route of ['on-now', 'guide']) {
    await bare.showScan('stage=checking_frequencies&frequencies_checked=16&frequencies_total=32')
    const {page, problems, close} = await open(bare, route)
    const view = page.locator(`#view-${route} .empty`)
    await view.getByText('Checking frequencies: 16 of 32').waitFor()
    assert.equal(await view.getByRole('progressbar').getAttribute('aria-valuenow'), '40')
    await shot(page, `web-${route}-scan`)
    await bare.showScan('stage=done')
    await view.getByText(/For TV, connect an aerial/).waitFor()
    assert.equal(await view.getByRole('progressbar').count(), 0)
    assert.deepEqual(problems, [])
    await close()
  }
})
