import {after, before, beforeEach, test} from 'node:test'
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
const PIN = '4821'
const PAGE_WAIT_MS = 25000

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
const options = {skip, timeout: 120000}
const children = []
let work
let base
let box
let token
let browser
let turn = 0

const introAlreadyPlayed = () => {
  const now = new Date()
  const day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, '0'),
    String(now.getDate()).padStart(2, '0')].join('-')
  localStorage.setItem('freetvbox.introPlayedOn', day)
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const openPage = async (route) => {
  const context = await browser.newContext({viewport: PHONE, deviceScaleFactor: 2, isMobile: true,
    hasTouch: true})
  await context.addCookies([{name: 'ftb_token', value: token, url: `${base}/`}])
  await context.addInitScript(introAlreadyPlayed)
  const page = await context.newPage()
  page.setDefaultTimeout(PAGE_WAIT_MS)
  await waitForPorts()
  await page.goto(`${base}/#${route}`)
  return {context, page}
}

const keepPicture = async (page, name) => {
  const folder = process.env.SETTINGS_PIN_CAPTURES
  if (folder) await page.screenshot({path: path.join(folder, `${name}.png`)})
}

const send = (method, route, body, visit = '') => fetch(`${base}/api/v1/${route}`, {method,
  headers: {'Authorization': `Bearer ${token}`, 'Content-Type': 'application/json',
    'X-Freetvbox-Visit': visit},
  body: body && JSON.stringify(body)})

const setPinOnTv = (pin) => fetch(`${box}/mock/settings-lock?pin=${pin}&turn=${++turn}`)

const lockSeenBy = async (visit) =>
  (await send('GET', 'settings-lock', undefined, visit)).json()

const isUnlocked = async (visit) => (await lockSeenBy(visit)).unlocked

const visitOf = (page) => page.evaluate(async () =>
  (await import('/dom.js')).requestHeaders()['X-Freetvbox-Visit'])

const question = async (page) => {
  await page.waitForSelector('#pin-ask[open]')
  return [await page.textContent('#pin-ask-title'), await page.textContent('#pin-ask-body')]
}

const typePin = async (page, pin = PIN) => {
  await page.waitForSelector('#pin-ask[open]')
  await page.waitForSelector('#pin-ask-pin:not(:read-only)')
  await page.fill('#pin-ask-pin', pin)
}

const loaded = async (page, store) => {
  for (let attempt = 0; attempt < 100; attempt++) {
    const ready = await page.evaluate(async (name) =>
      Boolean((await import(`/${name === 'kids' ? 'kids' : 'parental'}.js`))[name].state), store)
    if (ready) return
    await new Promise((resolve) => setTimeout(resolve, 50))
  }
  throw new Error(`${store} did not load`)
}

const asks = (page) => page.locator('#pin-ask[open]').count()

const go = (page, route) => page.evaluate((hash) => { location.hash = hash }, route)

const viewShown = (page, name) => page.waitForSelector(`#view-${name}`, {state: 'visible'})

const untilLocked = async (visit) => {
  for (let attempt = 0; attempt < 100 && await isUnlocked(visit); attempt++) {
    await new Promise((resolve) => setTimeout(resolve, 30))
  }
  assert.equal(await isUnlocked(visit), false)
}

const deletedCount = async () =>
  (await (await send('GET', 'recordings/deleted')).json()).recordings.length

before(async () => {
  if (skip) return
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'settings-pin-page-'))
  const mock = await startMock({readyMs: 60000})
  children.push(mock.child)
  box = `http://127.0.0.1:${mock.freetvboxdPort}`
  const data = path.join(work, 'data')
  token = execFileSync(await buildWebApp(), ['--data', data, '--new-token', 'test'])
    .toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--games', path.join(work, 'games'), '--recordings-root', path.join(work, 'root'),
    '--lengths-file', path.join(work, 'lengths.txt'), '--tvheadend-port',
    String(mock.tvheadendPort), '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  if (work) fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

beforeEach(async () => {
  if (skip) return
  await setPinOnTv(PIN)
})

test('with no PIN set, Settings opens and nothing asks', options, async () => {
  await setPinOnTv('')
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await go(page, 'settings/parental-controls')
  await viewShown(page, 'settings')
  assert.equal(await asks(page), 0)
  await context.close()
})

test('the Settings tab asks, and Cancel stays on the tab before', options, async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await page.click('#tabs a[data-view="settings"]')
  assert.deepEqual(await question(page),
    ['Type the Settings PIN', 'Settings are locked with a PIN.'])
  assert.equal(await page.textContent('#pin-ask-forgot'),
    'Forgot the PIN? Run freetvbox reset-pin on the computer that installed Freetvbox.')
  assert.equal(await page.isVisible('#view-settings'), false)
  await keepPicture(page, 'web-1-settings-asks')
  await page.click('#pin-ask-cancel')
  await page.waitForFunction(() => location.hash === '#guide')
  assert.deepEqual([await page.isVisible('#view-guide'), await page.isVisible('#view-settings')],
    [true, false])
  await page.click('#tabs a[data-view="settings"]')
  await typePin(page)
  await viewShown(page, 'settings')
  await keepPicture(page, 'web-2-settings-open')
  await context.close()
})

test('one PIN is enough for a visit, also for Parental controls and Kids', options, async () => {
  const {context, page} = await openPage('remote')
  await viewShown(page, 'remote')
  await go(page, 'settings/parental-controls')
  await typePin(page)
  await viewShown(page, 'settings')
  await loaded(page, 'parental')
  const changed = await page.evaluate(async () => {
    const {changeParental, parental} = await import('/parental.js')
    await changeParental({rating_limit: 'pg'})
    return parental.state.rating_limit
  })
  assert.equal(changed, 'pg')
  await go(page, 'settings/kids-menu')
  await loaded(page, 'kids')
  await page.evaluate(async () => (await import('/kids.js')).changeKids({locked: true}))
  await page.getByText('Bedtime works while Kids is open.').waitFor()
  await page.getByText('The full menu then stays until someone opens').waitFor()
  await page.getByRole('heading', {name: 'Lock', exact: true}).evaluate((heading) =>
    heading.scrollIntoView({block: 'start'}))
  await page.waitForTimeout(400)
  await keepPicture(page, 'web-3-kids-notes')
  await page.evaluate(async () => (await import('/kids.js')).changeKids({opens: 'power_on'}))
  await page.getByText('Bedtime works while Kids is open.').waitFor({state: 'detached'})
  assert.equal(await page.getByText('The full menu then stays until someone opens').count(), 0)
  await page.evaluate(async () => (await import('/kids.js')).changeKids({locked: false}))
  await go(page, 'watch')
  await viewShown(page, 'watch')
  await go(page, 'settings/system')
  await viewShown(page, 'settings')
  assert.equal(await asks(page), 0)
  assert.equal(await isUnlocked(await visitOf(page)), true)
  await context.close()
})

test('to leave Settings locks it again, and the next visit asks', options, async () => {
  const {context, page} = await openPage('remote')
  for (const next of ['guide', 'recordings', 'remote']) {
    await go(page, 'settings')
    await typePin(page)
    await viewShown(page, 'settings')
    const visit = await visitOf(page)
    assert.equal(await isUnlocked(visit), true)
    await go(page, next)
    await viewShown(page, next)
    await untilLocked(visit)
  }
  await go(page, 'settings')
  await question(page)
  await context.close()
})

test('the other tabs never ask', options, async () => {
  const {context, page} = await openPage('remote')
  for (const view of ['guide', 'recordings', 'scheduled', 'deleted', 'on-now', 'watch', 'games',
    'remote']) {
    await go(page, view)
    await viewShown(page, view)
    assert.equal(await asks(page), 0, view)
  }
  await context.close()
})

test('a link straight to Settings asks first, and Cancel opens the Remote', options, async () => {
  const {context, page} = await openPage('settings/kids-menu')
  await question(page)
  assert.equal(await page.isVisible('#view-settings'), false)
  await page.click('#pin-ask-cancel')
  await viewShown(page, 'remote')
  assert.equal(await page.isVisible('#view-settings'), false)
  await context.close()
})

test('a right PIN shows Settings before its lists arrive, also on a page that just opened', options,
  async () => {
    const {context, page} = await openPage('settings')
    await question(page)
    const held = Promise.withResolvers()
    await page.route('**/api/v1/agents', async (route) => {
      await held.promise
      await route.continue()
    })
    await typePin(page)
    await page.waitForSelector('#view-settings', {state: 'visible', timeout: 5000})
    held.resolve()
    await context.close()
  })

test('Back in the browser closes the question', options, async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await go(page, 'settings')
  await question(page)
  await page.goBack()
  await page.waitForSelector('#pin-ask', {state: 'hidden'})
  assert.equal(await page.evaluate(() => location.hash), '#guide')
  await go(page, 'settings')
  await typePin(page)
  await viewShown(page, 'settings')
  await context.close()
})

test('a wrong PIN asks again, and five wrong PINs say how long to wait', options, async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await go(page, 'settings')
  await typePin(page, '1111')
  await page.locator('#pin-ask-problem', {hasText: 'Wrong PIN.'}).waitFor()
  await keepPicture(page, 'web-4-wrong-pin')
  for (let i = 0; i < 4; i++) await typePin(page, '1111')
  await page.locator('#pin-ask-problem',
    {hasText: 'Too many wrong PINs. Try again in 60 seconds.'}).waitFor()
  await page.click('#pin-ask-cancel')
  await page.waitForFunction(() => location.hash === '#guide')
  assert.equal(await page.isVisible('#view-settings'), false)
  await context.close()
})

test('a new PIN on the TV during a visit asks again, then saves the change', options, async () => {
  const {context, page} = await openPage('settings')
  await typePin(page)
  await viewShown(page, 'settings')
  await setPinOnTv('1357')
  const saving = page.evaluate(async () => {
    const {saveSetting, settingsStore} = await import('/stores/settings.js')
    await saveSetting('clock', 24)
    return settingsStore.values.clock
  })
  await question(page)
  await typePin(page, '1357')
  assert.equal(await saving, 24)
  await context.close()
})

test('Pair another device asks after the unlock ends, and Cancel makes no code', options, async () => {
  const {context, page} = await openPage('settings/this-device')
  await typePin(page)
  await viewShown(page, 'settings')
  await send('POST', 'settings-lock/relock', undefined, await visitOf(page))
  await page.click('#invite')
  assert.deepEqual(await question(page),
    ['Type the Settings PIN', 'The PIN lets you pair another device.'])
  await keepPicture(page, 'web-5-pair-asks')
  await page.click('#pin-ask-cancel')
  await page.getByText('This needs the Settings PIN.').waitFor()
  assert.equal(await page.locator('#invite-sheet[open]').count(), 0)
  await page.click('#invite')
  await typePin(page)
  await page.waitForSelector('#invite-sheet[open]')
  await context.close()
})

test('Delete now and Empty Deleted ask one time for a visit to Deleted', options, async () => {
  const {recordings} = await (await send('GET', 'recordings')).json()
  for (const {uuid} of recordings.slice(0, 3)) await send('DELETE', `recordings/${uuid}`)
  assert.equal(await deletedCount(), 3)
  const {context, page} = await openPage('deleted')
  const deleteFirst = async () => {
    await page.locator('#deleted-app .episode-actions button').nth(1).click()
    await page.click('#confirm-action')
  }
  await page.locator('#deleted-app .card').first().waitFor()
  await deleteFirst()
  assert.deepEqual(await question(page),
    ['Type the Settings PIN', 'The PIN lets you delete recordings for good.'])
  await keepPicture(page, 'web-6-delete-asks')
  await page.click('#pin-ask-cancel')
  await page.getByText('This needs the Settings PIN.').waitFor()
  assert.equal(await deletedCount(), 3)
  await deleteFirst()
  await typePin(page)
  await page.getByText('Recording deleted').waitFor()
  assert.equal(await deletedCount(), 2)
  await page.getByRole('button', {name: 'Empty Deleted'}).click()
  await page.click('#confirm-action')
  await page.getByText('Deleted is empty', {exact: true}).waitFor()
  assert.equal(await asks(page), 0)
  assert.equal(await deletedCount(), 0)
  const visit = await visitOf(page)
  await go(page, 'remote')
  await untilLocked(visit)
  await context.close()
})

test('a game upload asks before the file leaves the phone', options, async () => {
  const {context, page} = await openPage('games')
  await viewShown(page, 'games')
  const file = {name: 'big.sfc', mimeType: 'application/octet-stream',
    buffer: Buffer.alloc(3 * 1024 * 1024)}
  await page.setInputFiles('#games-file', file)
  await question(page)
  await page.click('#pin-ask-cancel')
  await page.getByText('This needs the Settings PIN.').waitFor()
  assert.ok(!fs.existsSync(path.join(work, 'games/big.sfc')))
  await page.setInputFiles('#games-file', file)
  const sent = page.waitForResponse((response) => response.request().method() === 'PUT')
  await typePin(page)
  assert.equal((await sent).status(), 201)
  await context.close()
})

test('a page that opens on an older box asks nothing', options, async () => {
  const {context, page} = await openPage('remote')
  await page.route('**/api/v1/settings-lock', (route) =>
    route.fulfill({json: {on: true, wait_seconds: 0}}))
  await go(page, 'settings')
  await viewShown(page, 'settings')
  assert.equal(await asks(page), 0)
  await context.close()
})

test('a first PIN from the web app asks again only on the next visit', options, async () => {
  await setPinOnTv('')
  const {context, page} = await openPage('settings/settings-lock')
  await page.click('#settings-lock-new')
  await page.fill('#settings-lock-pin', PIN)
  await page.fill('#settings-lock-again', PIN)
  await page.click('#settings-lock-save')
  await page.getByText('PIN saved. Opening Settings now needs it.').waitFor()
  await keepPicture(page, 'web-7-lock-on')
  await page.evaluate(async () =>
    (await import('/stores/settings.js')).saveSetting('clock', 12))
  await go(page, 'settings/backup')
  assert.equal(await asks(page), 0)
  const visit = await visitOf(page)
  await go(page, 'remote')
  await untilLocked(visit)
  await go(page, 'settings')
  await question(page)
  await context.close()
})

const stopClock = async (page) => {
  await page.clock.install()
  await page.clock.pauseAt(Date.now() + 60000)
}

const atGuide = async (page) => {
  for (let attempt = 0; attempt < 100; attempt++) {
    if (await page.evaluate(() => location.hash) === '#guide') return
    await new Promise((resolve) => setTimeout(resolve, 30))
  }
  throw new Error('The Guide did not come back')
}

const openWithClock = async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await stopClock(page)
  await go(page, 'settings')
  await question(page)
  return {context, page}
}

const typeKeys = (page, keys) => page.locator('#pin-ask-pin').pressSequentially(keys)

const checking = (page) => page.evaluate(() => ({
  open: document.querySelector('#pin-ask').open,
  waits: !document.querySelector('#pin-ask-wait').hidden,
  typed: document.querySelector('#pin-ask-pin').value,
  inactive: document.querySelector('#pin-ask-pin').readOnly,
  focused: document.activeElement.id,
  problem: document.querySelector('#pin-ask-problem').textContent}))

const unlockAnswered = (page) => page.waitForResponse(/settings-lock\/unlock/)

test('a right PIN opens Settings after 1 second, and later keys go nowhere', options, async () => {
  const {context, page} = await openWithClock()
  const answered = unlockAnswered(page)
  await typeKeys(page, PIN)
  await answered
  await page.keyboard.type('77')
  await page.keyboard.press('Backspace')
  await page.clock.runFor(900)
  assert.deepEqual(await checking(page), {open: true, waits: true, typed: PIN, inactive: true,
    focused: 'pin-ask-pin', problem: ''})
  assert.equal(await page.isVisible('#view-settings'), false)
  await page.clock.runFor(200)
  await viewShown(page, 'settings')
  assert.equal(await asks(page), 0)
  await context.close()
})

test('a wrong PIN shows after 1 second, with an empty field and the cursor in it', options,
  async () => {
    const {context, page} = await openWithClock()
    const answered = unlockAnswered(page)
    await typeKeys(page, '1111')
    await answered
    await page.clock.runFor(900)
    assert.equal((await checking(page)).problem, '')
    await page.clock.runFor(200)
    await page.locator('#pin-ask-problem', {hasText: 'Wrong PIN.'}).waitFor()
    assert.deepEqual(await checking(page), {open: true, waits: false, typed: '', inactive: false,
      focused: 'pin-ask-pin', problem: 'Wrong PIN.'})
    await context.close()
  })

test('a slow answer waits for the box and no longer', options, async () => {
  const {context, page} = await openWithClock()
  const held = Promise.withResolvers()
  await page.route('**/settings-lock/unlock', async (route) => {
    await held.promise
    await route.continue()
  })
  await typeKeys(page, PIN)
  await page.clock.runFor(5000)
  assert.deepEqual([(await checking(page)).open, (await checking(page)).waits], [true, true])
  held.resolve()
  await viewShown(page, 'settings')
  await context.close()
})

test('Cancel during the wait opens nothing and leaves Settings locked', options, async () => {
  for (const cancel of [(page) => page.click('#pin-ask-cancel'),
    (page) => page.keyboard.press('Escape')]) {
    const {context, page} = await openWithClock()
    const answered = unlockAnswered(page)
    await typeKeys(page, PIN)
    await answered
    const visit = await visitOf(page)
    await cancel(page)
    await atGuide(page)
    await untilLocked(visit)
    await page.clock.runFor(3000)
    assert.deepEqual([await page.isVisible('#view-settings'), await asks(page)], [false, 0])
    await go(page, 'settings')
    await question(page)
    assert.deepEqual(await checking(page), {open: true, waits: false, typed: '', inactive: false,
      focused: 'pin-ask-pin', problem: ''})
    await context.close()
  }
})

test('the current PIN on the Settings lock page has the same wait', options, async () => {
  const {context, page} = await openPage('settings/settings-lock')
  await typePin(page)
  await page.click('#settings-lock-off')
  await stopClock(page)
  await page.fill('#settings-lock-old', PIN)
  const answered = unlockAnswered(page)
  await page.click('#settings-lock-save')
  await answered
  await page.clock.runFor(900)
  assert.equal(await page.isVisible('#settings-lock-wait'), true)
  assert.equal((await (await send('GET', 'settings-lock')).json()).on, true)
  await page.click('#settings-lock-cancel')
  await page.clock.runFor(3000)
  const kept = await lockSeenBy(await visitOf(page))
  assert.deepEqual([kept.on, kept.unlocked], [true, true])
  await page.click('#settings-lock-off')
  await page.fill('#settings-lock-old', PIN)
  await page.click('#settings-lock-save')
  await page.clock.runFor(1100)
  await page.getByText('Settings lock turned off').waitFor()
  assert.equal((await (await send('GET', 'settings-lock')).json()).on, false)
  await context.close()
})

const neverAnswers = () => {}

test('a relock with no answer keeps no parent out of Settings, and the next visit asks', options, async () => {
  const {context, page} = await openPage('settings')
  await typePin(page)
  await viewShown(page, 'settings')
  await page.route('**/settings-lock/relock', neverAnswers)
  await go(page, 'guide')
  await viewShown(page, 'guide')
  const tapped = Date.now()
  await go(page, 'settings')
  await question(page)
  assert.ok(Date.now() - tapped < 2500)
  await typePin(page)
  await viewShown(page, 'settings')
  await context.close()
})

test('with no PIN, Settings opens after 3 seconds when the lock gives no answer', options,
  async () => {
    await setPinOnTv('')
    const {context, page} = await openPage('guide')
    await viewShown(page, 'guide')
    await page.route('**/api/v1/settings-lock', neverAnswers)
    const tapped = Date.now()
    await go(page, 'settings')
    await viewShown(page, 'settings')
    assert.ok(Date.now() - tapped < 5000)
    assert.equal(await asks(page), 0)
    await context.close()
  })

test('the question does not come up on a tab that was opened after Settings', options, async () => {
  const {context, page} = await openPage('remote')
  await viewShown(page, 'remote')
  const held = Promise.withResolvers()
  await page.route('**/api/v1/settings-lock', async (route) => {
    await held.promise
    await route.continue()
  })
  await go(page, 'settings')
  await go(page, 'guide')
  await viewShown(page, 'guide')
  const answered = page.waitForResponse(/settings-lock$/)
  held.resolve()
  await answered
  await page.waitForTimeout(300)
  assert.deepEqual([await asks(page), await page.isVisible('#view-guide')], [0, true])
  await context.close()
})

test('the series sheet says where older episodes go', options, async () => {
  await setPinOnTv('')
  for (const [keeps, words] of [[true, 'Older episodes move to Deleted when a new one finishes.'],
    [false, 'Older episodes are deleted when a new one finishes.']]) {
    await send('PATCH', 'settings', {keep_deleted_recordings: keeps})
    const {context, page} = await openPage('scheduled')
    await viewShown(page, 'scheduled')
    await page.evaluate(async () => (await import('/guide.js')).openSeriesOptions({title: 'Vera',
      start_early: 2, finish_late: 10, keep: 3}))
    await page.getByText(words).waitFor()
    await context.close()
  }
  await send('PATCH', 'settings', {keep_deleted_recordings: true})
})

test('a page that goes away in the second after a right PIN leaves nothing open', options,
  async () => {
    const {context, page} = await openPage('guide')
    await viewShown(page, 'guide')
    await go(page, 'settings')
    await question(page)
    const answered = unlockAnswered(page)
    await typeKeys(page, PIN)
    await answered
    await page.goto('about:blank')
    await page.goto(`${base}/#settings`)
    await question(page)
    assert.equal(await page.isVisible('#view-settings'), false)
    await context.close()
  })

test('after a lost answer to the right PIN and Cancel, the next visit asks', options, async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await page.route('**/settings-lock/unlock', async (route) => {
    await route.fetch()
    await route.abort()
  })
  await go(page, 'settings')
  await question(page)
  const visit = await visitOf(page)
  await typeKeys(page, PIN)
  await page.locator('#pin-ask-problem', {hasText: 'reach'}).waitFor()
  assert.equal(await isUnlocked(visit), true)
  await page.click('#pin-ask-cancel')
  await atGuide(page)
  await untilLocked(visit)
  await go(page, 'settings')
  await question(page)
  assert.equal(await page.isVisible('#view-settings'), false)
  await context.close()
})

test('after a lost relock, the next visit asks and a delete for good asks', options, async () => {
  const {context, page} = await openPage('guide')
  await viewShown(page, 'guide')
  await go(page, 'settings')
  await typePin(page)
  await viewShown(page, 'settings')
  const visit = await visitOf(page)
  await page.route('**/settings-lock/relock', (route) => route.abort())
  await go(page, 'guide')
  await viewShown(page, 'guide')
  assert.equal(await isUnlocked(visit), true)
  assert.equal(await isUnlocked(await visitOf(page)), false)
  page.evaluate(async () => (await import('/dom.js')).api('DELETE',
    `recordings/deleted/${'a'.repeat(32)}`)).catch(() => {})
  assert.equal((await question(page))[1], 'The PIN lets you delete recordings for good.')
  await page.click('#pin-ask-cancel')
  await go(page, 'settings')
  await question(page)
  assert.equal(await page.isVisible('#view-settings'), false)
  await context.close()
})

test('a second tab asks for itself, and to leave it does not lock the first', options, async () => {
  const {context, page} = await openPage('settings')
  await typePin(page)
  await viewShown(page, 'settings')
  const second = await context.newPage()
  second.setDefaultTimeout(PAGE_WAIT_MS)
  await second.goto(`${base}/#settings`)
  await typePin(second)
  await viewShown(second, 'settings')
  const visit = await visitOf(second)
  await go(second, 'guide')
  await viewShown(second, 'guide')
  await untilLocked(visit)
  await page.evaluate(async () =>
    (await import('/stores/settings.js')).saveSetting('clock', 24))
  assert.equal(await asks(page), 0)
  assert.equal(await isUnlocked(await visitOf(page)), true)
  await context.close()
})
