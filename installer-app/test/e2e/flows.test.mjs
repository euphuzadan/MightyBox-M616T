import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {_electron as electron} from 'playwright-core'
import electronPath from 'electron'
import {goodBackup} from '../../../installer/test/backup-fixtures.js'

const appDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..')
const shotsDir = process.env.FREETVBOX_E2E_SHOTS

const launch = async (env = {}, home = null) => {
  const isOwnHome = !home
  home ??= await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-installer-e2e-'))
  const app = await electron.launch({
    executablePath: electronPath,
    args: [appDir],
    env: {...process.env, FREETVBOX_FAKE_BOX: '1', FREETVBOX_QUIET_WINDOW: '1',
      FREETVBOX_FAKE_STEP_MS: '20', FREETVBOX_HOME: path.join(home, 'state'),
      FREETVBOX_USER_DATA: path.join(home, 'user-data'), ...env}
  })
  const page = await app.firstWindow()
  await page.waitForSelector('h1')
  if (shotsDir) {
    await app.evaluate(({BrowserWindow}, size) =>
      BrowserWindow.getAllWindows()[0].setContentSize(...size), SHOT_SIZE)
    await page.waitForFunction((width) => innerWidth === width, SHOT_SIZE[0])
  }
  return {app, page, close: async () => {
    await app.evaluate(({app: running}) => running.exit(0)).catch(() => {})
    await app.close()
    if (isOwnHome) await fs.rm(home, {recursive: true, force: true})
  }}
}

const shot = async (page, name) => {
  if (shotsDir) await page.screenshot({path: path.join(shotsDir, `${name}.png`)})
}

const SHOT_SIZE = [776, 632]

const click = (page, action) => page.click(`[data-action="${action}"]`)

test('install: find, confirm with the questions, fail, try again, done with no question', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_FAIL: 'Find TV channels',
    FREETVBOX_FAKE_KEPT: '1'})
  try {
    assert.equal(await page.textContent('h1'), 'Freetvbox')
    await shot(page, 'e2e-start')
    await click(page, 'begin')
    assert.equal(await page.textContent('h1'), 'Before you start')
    assert.equal(await page.isDisabled('[data-action="show-service-mode"]'), true)
    await click(page, 'toggle-ownership')
    await click(page, 'show-service-mode')
    assert.equal(await page.isDisabled('[data-action="find"]'), true)
    await page.click('[data-option="button-123"]')
    await shot(page, 'e2e-service-mode')
    await click(page, 'find')
    await page.waitForSelector('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.match(await page.textContent('.facts'), /M616T/)
    await page.click('[data-choice="fresh"]')
    assert.equal(await page.getAttribute('[data-choice="fresh"]', 'aria-checked'), 'true')
    await shot(page, 'e2e-confirm')
    await click(page, 'install')
    await page.waitForSelector('text=The install stopped')
    assert.match(await page.textContent('.advice-text'), /Then click Try again\.$/)
    await shot(page, 'e2e-stopped')
    await click(page, 'try-again')
    await page.waitForSelector('text=Freetvbox is ready', {timeout: 20000})
    assert.equal(await page.$('#overlay .modal'), null)
    assert.match(await page.textContent('.next-steps'), /192\.0\.2\.41/)
    assert.equal(await page.$('.qr'), null)
    await shot(page, 'e2e-done')
  } finally {
    await close()
  }
})

const getReady = async (page) => {
  await click(page, 'begin')
  await click(page, 'toggle-ownership')
  await click(page, 'show-service-mode')
  await page.click('[data-option="numbers"]')
  await click(page, 'find')
}

const goToConfirm = async (page) => {
  await getReady(page)
  await page.click('[data-host="192.0.2.40"]')
  await click(page, 'continue')
  await page.waitForSelector('text=Install MightyBox on this box?')
}

const isChecked = (page, choice) => page.getAttribute(`[data-choice="${choice}"]`, 'aria-checked')

test('without an aerial: the choice, back again, by key, and no search', async () => {
  const {page, close} = await launch()
  try {
    await goToConfirm(page)
    assert.equal(await isChecked(page, 'find-tv'), 'true')
    await page.click('[data-choice="import-series"]')
    await page.click('[data-choice="without-tv"]')
    assert.equal(await page.isDisabled('[data-choice="import-recordings"]'), true)
    assert.match(await page.textContent('.source-note'), /stay on the hard drive/)
    await shot(page, 'e2e-without-tv')
    await page.press('[data-choice="without-tv"]', 'ArrowUp')
    assert.equal(await page.evaluate(() => document.activeElement.dataset.choice), 'find-tv')
    assert.equal(await page.isDisabled('[data-choice="import-recordings"]'), false)
    assert.equal(await isChecked(page, 'import-series'), 'false')
    await page.press('[data-choice="find-tv"]', 'ArrowDown')
    await click(page, 'back')
    await click(page, 'continue')
    await page.waitForSelector('[data-choice="without-tv"][aria-checked="true"]')
    await click(page, 'install')
    await page.waitForSelector('text=Freetvbox is ready, without TV channels', {timeout: 20000})
  } finally {
    await close()
  }
})

test('without an aerial: a stopped install shows the choice, and Change my choices has it', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_CHOSE_WITHOUT_TV: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=You chose to install without TV channels.')
    await click(page, 'other-way')
    await page.waitForSelector('[data-choice="without-tv"][aria-checked="true"]')
    await page.click('[data-choice="find-tv"]')
    await click(page, 'install')
    await page.waitForSelector('text=34 TV channels', {timeout: 20000})
  } finally {
    await close()
  }
})

const setSmallWindow = async ({app, page}) => {
  await app.evaluate(({BrowserWindow}) => {
    const [window] = BrowserWindow.getAllWindows()
    window.setSize(...window.getMinimumSize())
  })
  await page.waitForFunction(() => innerWidth <= 760)
}

const SMALLEST_VIEW = [760, 612]

test('the pages before the search fit the smallest window, with every line in view', async () => {
  const {app, page, close} = await launch()
  const hiddenHeight = () => page.$eval('#view', (view) => view.scrollHeight - view.clientHeight)
  try {
    await app.evaluate(({BrowserWindow}, [width, height]) => {
      const [window] = BrowserWindow.getAllWindows()
      window.setMinimumSize(width, height)
      window.setContentSize(width, height)
    }, SMALLEST_VIEW)
    await page.waitForFunction(([width, height]) => innerWidth === width && innerHeight === height, SMALLEST_VIEW)
    await click(page, 'begin')
    assert.equal(await hiddenHeight(), 0)
    await click(page, 'toggle-ownership')
    await click(page, 'show-service-mode')
    assert.equal(await hiddenHeight(), 0)
    for (const remote of ['numbers', 'button-123']) {
      await page.click(`[data-option="${remote}"]`)
      assert.equal(await hiddenHeight(), 0, remote)
    }
  } finally {
    await close()
  }
})

const waitUntilInView = (page, selector) => page.waitForFunction((wanted) => {
  const [element, view] = [wanted, '#view'].map((name) => document.querySelector(name)?.getBoundingClientRect())
  return element && element.top >= view.top - 1 && element.bottom <= view.bottom + 1
}, selector, {timeout: 3000})

const pressOnSource = async (page, key) => {
  await waitUntilSettled(page)
  await page.focus('.source-list [aria-checked="true"]')
  await page.keyboard.press(key)
}

const waitUntilSettled = (page) => page.waitForFunction(() => !document.body.classList.contains('is-settling'))

const answerFileDialog = ({app, file}) => app.evaluate(({dialog}, filePath) => {
  dialog.showOpenDialog = async () => ({canceled: !filePath, filePaths: filePath ? [filePath] : []})
}, file)

const badBackup = async () => {
  const folder = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-bad-backup-'))
  const file = path.join(folder, 'notes.json')
  await fs.writeFile(file, 'not a backup')
  return {folder, file}
}

test('a file row with no file never blocks an install without TV channels, in mixed orders', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_KEPT: '1', FREETVBOX_FAKE_FAIL: 'Copy Freetvbox,Start TVHeadend'})
  const isInstallOff = () => page.isDisabled('[data-action="install"]')
  const chooseEmptyFile = async () => {
    await pressOnSource(page, 'ArrowDown')
    assert.equal(await isChecked(page, 'file'), 'true')
    assert.equal(await isInstallOff(), true)
  }
  try {
    await answerFileDialog({app, file: null})
    await goToConfirm(page)
    await chooseEmptyFile()
    await page.click('[data-choice="without-tv"]')
    assert.deepEqual([await isChecked(page, 'last-install'), await isInstallOff()], ['true', false])
    await page.click('[data-choice="find-tv"]')
    assert.deepEqual([await isChecked(page, 'last-install'), await isInstallOff()], ['true', false])
    await chooseEmptyFile()
    await click(page, 'back')
    await click(page, 'continue')
    await page.waitForSelector('text=Install Freetvbox on this box?')
    assert.deepEqual([await isChecked(page, 'last-install'), await isInstallOff()], ['true', false])
    await chooseEmptyFile()
    await page.click('[data-choice="without-tv"]')
    await click(page, 'install')
    await page.waitForSelector('text=The install stopped')
    assert.doesNotMatch(await page.textContent('main'), /doesn’t have your choices/)
    await click(page, 'try-again')
    await page.waitForSelector('text=The install stopped')
    await page.waitForSelector('[data-action="find-again"]')
    await click(page, 'find-again')
    await page.waitForSelector('[data-host="192.0.2.40"]')
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=You chose to install without TV channels.')
    await click(page, 'other-way')
    await page.waitForSelector('[data-choice="without-tv"][aria-checked="true"]')
    await click(page, 'back')
    await click(page, 'continue')
    await page.waitForSelector('text=You chose to install without TV channels.')
    await click(page, 'carry-on')
    await page.waitForSelector('text=Freetvbox is ready, without TV channels', {timeout: 20000})
  } finally {
    await close()
  }
})

test('an unread hard drive stops Finish the install only when the install reads it', async () => {
  for (const choseWithoutTv of ['1', '0']) {
    const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_KEPT: 'unread',
      FREETVBOX_FAKE_CHOSE_WITHOUT_TV: choseWithoutTv})
    try {
      await getReady(page)
      await page.click('[data-host="192.0.2.40"]')
      await click(page, 'continue')
      await page.waitForSelector('text=The last install didn’t finish')
      await click(page, 'carry-on')
      await page.waitForSelector(choseWithoutTv === '1' ? 'text=Freetvbox is ready, without TV channels'
        : 'text=couldn’t be read', {timeout: 20000})
    } finally {
      await close()
    }
  }
})

test('in the smallest window a failed way back to Fetch shows its message, for each choice', async () => {
  for (const kept of ['1', '']) {
    const {app, page, close} = await launch({FREETVBOX_FAKE_KEPT: kept, FREETVBOX_FAKE_FETCH_FAIL: '3'})
    const fail = async () => {
      await click(page, 'go-back-to-fetch')
      await page.click('#overlay .btn.primary')
      await page.waitForSelector('text=confirm that the box will start')
      await waitUntilInView(page, '.confirm .notice.is-error')
    }
    try {
      await setSmallWindow({app, page})
      await goToConfirm(page)
      await fail()
      await shot(page, `e2e-way-back-failed-${kept ? 'kept' : 'first'}`)
      await page.click('[data-choice="without-tv"]')
      await fail()
      await click(page, 'back')
      await click(page, 'continue')
      await page.waitForSelector('text=Install Freetvbox on this box?')
      assert.equal(await page.$('.confirm .notice.is-error'), null)
      await fail()
      await click(page, 'go-back-to-fetch')
      await page.click('#overlay .btn.primary')
      await page.waitForSelector('text=The box is going back to Fetch')
    } finally {
      await close()
    }
  }
})

test('in the smallest window a file that is no backup says so in view, until another choice', async () => {
  const {folder, file} = await badBackup()
  const {app, page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  const chooseBadFile = async () => {
    await page.click('[data-action="choose-file"]')
    await page.waitForSelector('.confirm .notice.is-error')
    await waitUntilInView(page, '.confirm .notice.is-error')
  }
  try {
    await answerFileDialog({app, file})
    await setSmallWindow({app, page})
    await goToConfirm(page)
    for (const next of ['fresh', 'without-tv']) {
      await chooseBadFile()
      await shot(page, `e2e-bad-file-${next}`)
      await page.click(`[data-choice="${next}"]`)
      assert.equal(await page.$('.confirm .notice.is-error'), null, next)
    }
  } finally {
    await close()
    await fs.rm(folder, {recursive: true, force: true})
  }
})

test('in the smallest window a stopped step is in view when every step shows', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_FAIL: 'Restart once more', FREETVBOX_FAKE_STEP_MS: '150'})
  try {
    await setSmallWindow({app, page})
    await goToConfirm(page)
    await page.click('[data-choice="without-tv"]')
    await click(page, 'install')
    await page.waitForSelector('.phase.is-running')
    await click(page, 'toggle-steps')
    await page.waitForSelector('text=The install stopped', {timeout: 20000})
    await waitUntilInView(page, '.phase.is-failed')
    await shot(page, 'e2e-stopped-all-steps')
  } finally {
    await close()
  }
})

test('a no signal page opens at its top, and Continue goes on to the last page', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_NO_SIGNAL: '1', FREETVBOX_FAKE_TRIAL: '1',
    FREETVBOX_FAKE_STEP_MS: '150'})
  const placeOf = () => page.evaluate(() => document.querySelector('#view').scrollTop)
  try {
    await setSmallWindow({app, page})
    await goToConfirm(page)
    await click(page, 'install')
    await page.waitForSelector('.phase.is-running')
    await click(page, 'toggle-steps')
    await page.evaluate(() => {
      const view = document.querySelector('#view')
      setInterval(() => {
        if (document.querySelector('h1').textContent !== 'No TV signal') view.scrollTop = 1000
        globalThis.lowest = Math.max(globalThis.lowest ?? 0, view.scrollTop)
      }, 20)
    })
    await page.waitForSelector('.no-signal', {timeout: 20000})
    assert.equal(await placeOf(), 0)
    assert.ok(await page.evaluate(() => globalThis.lowest) > 0)
    await waitUntilSettled(page)
    await click(page, 'signal-continue')
    await page.waitForSelector('text=Freetvbox is ready, without TV channels', {timeout: 20000})
  } finally {
    await close()
  }
})

test('a chosen file is gone after a look at another box, and the first box still installs', async () => {
  const {folder, file} = await badBackup()
  await fs.writeFile(file, JSON.stringify(goodBackup()))
  const {app, page, close} = await launch()
  const open = async (host) => {
    await click(page, 'show-address')
    await page.fill('#address', host)
    await page.click('[type="submit"]')
  }
  try {
    await answerFileDialog({app, file})
    await goToConfirm(page)
    await page.click('[data-action="choose-file"]')
    await page.waitForSelector('[data-choice="file"][aria-checked="true"]')
    await click(page, 'back')
    await open('192.0.2.46')
    await page.waitForSelector('text=Set up the empty hard drive')
    await click(page, 'back')
    await open('192.0.2.40')
    await page.waitForSelector('text=Install Freetvbox on this box?')
    assert.equal(await page.isDisabled('[data-action="install"]'), false)
  } finally {
    await close()
    await fs.rm(folder, {recursive: true, force: true})
  }
})

test('a file or no TV channels chosen for one box never reaches the next box', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  try {
    await goToConfirm(page)
    await pressOnSource(page, 'ArrowDown')
    await page.click('[data-choice="without-tv"]')
    await click(page, 'back')
    await click(page, 'show-address')
    await page.fill('#address', '192.0.2.45')
    await page.click('[type="submit"]')
    await page.waitForSelector('text=Install Freetvbox on this box?')
    assert.deepEqual([await isChecked(page, 'find-tv'), await isChecked(page, 'last-install')], ['true', 'true'])
    assert.equal(await page.isDisabled('[data-action="install"]'), false)
  } finally {
    await close()
  }
})

const openServiceMode = async (page) => {
  await click(page, 'begin')
  await click(page, 'toggle-ownership')
  await click(page, 'show-service-mode')
  await page.click('[data-option="button-123"]')
}

const openManage = async (page) => {
  await click(page, 'manage')
}

const chooseByKey = async ({page, key, times = 1}) => {
  for (let count = 0; count < times; count++) {
    await page.press('.source-list [aria-checked="true"]', key)
    await page.waitForTimeout(900)
  }
}

test('arrow keys choose the source, Fetch opens last, and its unticked row stays unticked', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  const favourites = '[data-choice="import-favourites"]'
  const isInert = () => page.$eval('.fold', (fold) => fold.inert)
  const focused = () => page.evaluate(() => document.activeElement.dataset.choice)
  const isNoteSeen = () => page.evaluate(() => {
    const note = document.querySelector('.source-note').getBoundingClientRect()
    const view = document.querySelector('#view').getBoundingClientRect()
    return note.bottom <= view.bottom + 1 && note.top >= view.top
  })
  try {
    await page.setViewportSize({width: 760, height: 640})
    await goToConfirm(page)
    await page.waitForTimeout(600)
    assert.deepEqual(await page.$$eval('.source-list [role="radio"]', (radios) =>
      radios.map(({dataset}) => dataset.choice)), ['last-install', 'file', 'fresh', 'fetch'])
    assert.equal(await isInert(), true)
    await chooseByKey({page, key: 'ArrowDown'})
    assert.equal(await focused(), 'file')
    assert.equal(await isNoteSeen(), true)
    assert.equal(await page.isDisabled('[data-action="install"]'), true)
    await chooseByKey({page, key: 'ArrowDown'})
    assert.equal(await focused(), 'fresh')
    assert.equal(await isNoteSeen(), true)
    assert.match(await page.textContent('#spoken'), /settings stay on the hard drive/)
    await chooseByKey({page, key: 'ArrowDown'})
    assert.equal(await isInert(), false)
    assert.equal(await page.textContent('#spoken'), 'The Fetch settings are shown.')
    await page.click(favourites)
    await chooseByKey({page, key: 'ArrowDown'})
    assert.equal(await focused(), 'last-install')
    await chooseByKey({page, key: 'ArrowUp'})
    assert.equal(await page.getAttribute(favourites, 'aria-checked'), 'false')
    await click(page, 'install')
    await page.waitForSelector('text=Freetvbox is ready', {timeout: 20000})
    assert.match(await page.textContent('.came-back'), /14 series recordings/)
    assert.doesNotMatch(await page.textContent('main'), /favourite channel|matched more than one/)
  } finally {
    await close()
  }
})

test('the last install comes back with one click on Install, and the end page says so', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  try {
    await goToConfirm(page)
    await click(page, 'install')
    await page.waitForSelector('text=Freetvbox is ready', {timeout: 20000})
    const words = (await page.textContent('.came-back')).replace(/\s+/g, ' ')
    assert.match(words, /12 Freetvbox recordings and 32 Fetch recordings/)
    assert.match(words, /Still on the hard drive\s*Your Fetch settings/)
  } finally {
    await close()
  }
})

test('with reduced motion the Fetch settings change without an animation', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  try {
    await page.emulateMedia({reducedMotion: 'reduce'})
    await goToConfirm(page)
    await page.waitForSelector('.fold', {state: 'attached'})
    await page.waitForTimeout(600)
    const moving = await page.evaluate(() => {
      document.querySelector('[data-choice="fetch"]').click()
      const fold = document.querySelector('.fold')
      return [fold.getAnimations().length, fold.offsetHeight > 0]
    })
    assert.deepEqual(moving, [0, true])
  } finally {
    await close()
  }
})

test('typed address: a wrong address shows a message, a right one goes straight to Confirm', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1'})
  try {
    await getReady(page)
    await page.waitForSelector('section[aria-busy]', {state: 'detached'})
    assert.equal(await page.$('.searching'), null)
    await page.fill('#address', '198.51.100.7')
    await page.click('[data-form="connect"] button[type="submit"]')
    await page.waitForSelector('text=No reply from 198.51.100.7.')
    await page.fill('#address', '192.0.2.77')
    await page.press('#address', 'Enter')
    await page.waitForSelector('text=Install MightyBox on this box?')
    await click(page, 'back')
    await page.waitForSelector('[data-host="192.0.2.77"][aria-checked="true"]')
    await page.waitForTimeout(700)
    assert.equal(await page.textContent('h1'), 'Find the box')
    assert.equal(await page.$('#address'), null)
    await click(page, 'show-address')
    assert.equal(await page.inputValue('#address'), '')
  } finally {
    await close()
  }
})

test('the end of the search leaves the cursor where the person types', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_STEP_MS: '1500'})
  try {
    await getReady(page)
    await page.waitForSelector('section[aria-busy]')
    await page.click('#address')
    await page.keyboard.type('10.204')
    await page.waitForSelector('section[aria-busy]', {state: 'detached'})
    assert.deepEqual(await page.evaluate(() => {
      const {id, selectionStart} = document.activeElement
      return [id, selectionStart]
    }), ['address', 6])
    await shot(page, 'e2e-typing')
    await page.keyboard.type('.236.90')
    assert.equal(await page.inputValue('#address'), '10.204.236.90')
  } finally { await close() }
})

test('a search that finds a box leaves a half typed address alone', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STEP_MS: '1500'})
  try {
    await getReady(page)
    await page.waitForSelector('section[aria-busy]')
    await page.click('#address')
    await page.keyboard.type('10.204')
    await page.waitForSelector('section[aria-busy]', {state: 'detached'})
    assert.equal(await page.textContent('h1'), 'Find the box')
    await page.keyboard.type('.236.90')
    assert.equal(await page.inputValue('#address'), '10.204.236.90')
  } finally { await close() }
})

test('Service Mode address: one question, then straight to Confirm at the home address', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_NEARBY: '1'})
  const connect = async () => {
    await page.fill('#address', '10.204.236.90')
    await page.click('[data-form="connect"] button[type="submit"]')
    await page.waitForSelector('text=Let the installer reach the box')
  }
  try {
    await getReady(page)
    await page.waitForSelector('text=Your box is on this network.')
    await connect()
    await shot(page, 'e2e-reach-question')
    assert.equal(await page.evaluate(() => Boolean(document.activeElement.closest('#overlay'))), true)
    await page.waitForSelector('body:not(.is-settling)')
    await page.keyboard.press('Escape')
    await page.waitForSelector('text=Click Connect to try again.')
    await connect()
    await page.click('.modal button[type="submit"]')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.match(await page.textContent('.facts'), /192\.0\.2\.40/)
  } finally {
    await close()
  }
})

test('a black TV: Find it for me asks once, then goes to Confirm at the home address', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_NEARBY: '1'})
  const find = async () => {
    await click(page, 'find-hidden')
    await page.waitForSelector('text=Let the installer find the box')
    await page.waitForSelector('body:not(.is-settling)')
  }
  try {
    await getReady(page)
    await page.waitForSelector('text=Your box is on this network.')
    await find()
    await page.keyboard.press('Escape')
    await page.waitForSelector('text=Click Find it for me to try again.')
    await find()
    await page.click('.modal button[type="submit"]')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.match(await page.textContent('.facts'), /192\.0\.2\.40/)
  } finally {
    await close()
  }
})

test('a failed search can be copied, and posted on GitHub in the browser', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_NEARBY: '1',
    FREETVBOX_FAKE_HIDDEN: '0'})
  try {
    await app.evaluate(({shell, clipboard}) => {
      globalThis.kept = {links: [], copies: []}
      shell.openExternal = async (link) => globalThis.kept.links.push(link)
      clipboard.writeText = (text) => globalThis.kept.copies.push(text)
    })
    await getReady(page)
    await page.waitForSelector('text=Your box is on this network.')
    await click(page, 'find-hidden')
    await page.waitForSelector('text=Let the installer find the box')
    await page.waitForSelector('body:not(.is-settling)')
    await page.click('.modal button[type="submit"]')
    await page.fill('#address', '10.9.8.7')
    await click(page, 'copy-details')
    await page.waitForSelector('[data-action="copy-details"]:text("Copied")')
    await click(page, 'post-on-github')
    await page.waitForTimeout(200)
    const {links, copies} = await app.evaluate(() => globalThis.kept)
    assert.equal(copies.length, 2)
    assert.match(copies[0], /^Log file: \S+-app\.log\nMightyBox Installer .*\nComputer: .*\nStarted: /)
    assert.match(copies[0], /chose begin\n.*screen before-you-start\n/)
    assert.match(copies[0], /chose find-hidden\n.*search started\n[^]*chose answer\n[^]*search ended after [\d.]+ s: hidden-no-reply: /)
    assert.doesNotMatch(copies[0], /10\.9\.8\.7/)
    assert.equal(links.length, 1)
    assert.match(links[0], /^https:\/\/github\.com\/euphuzadan\/MightyBox-M616T\/discussions\/new\?category=q-a&title=/)
    if (process.env.FREETVBOX_E2E_LINK) await fs.writeFile(process.env.FREETVBOX_E2E_LINK, links[0])
  } finally {
    await close()
  }
})

test('a Service Mode box reached through the other path still asks for the ownership tick',
  async () => {
    const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1'})
    try {
      await openManage(page)
      await page.waitForSelector('text=No box with Freetvbox on this network.')
      await page.waitForSelector('body:not(.is-settling)')
      await page.fill('#address', '192.0.2.77')
      await page.press('#address', 'Enter')
      await click(page, 'continue')
      await click(page, 'install')
      assert.equal(await page.isDisabled('[data-action="confirm-install"]'), true)
      await page.waitForSelector('body:not(.is-settling)')
      await page.keyboard.press('Escape')
      assert.equal(await page.$('#overlay .modal'), null)
      assert.equal(await page.evaluate(() => document.activeElement.dataset.action), 'install')
    } finally {
      await close()
    }
  })

test('repair or uninstall: the one box with Freetvbox opens straight away, Update runs to Done',
  async () => {
    const {page, close} = await launch()
    try {
      await openManage(page)
      await page.waitForSelector('text=Freetvbox 0.104.0 is on this box')
      await shot(page, 'e2e-box')
      assert.match(await page.textContent('[data-action="update"]'), /^Update to \d+\.\d+\.\d+$/)
      await click(page, 'update')
      await page.waitForSelector('text=Updating Freetvbox')
      await page.waitForSelector('text=Freetvbox is updated', {timeout: 20000})
    } finally {
      await close()
    }
  })

test('bring in: only the ticked recordings come in, and what is left can be deleted', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  try {
    await openManage(page)
    await page.click('[data-option="bring-in"]')
    await click(page, 'choose-bring-in')
    await page.waitForSelector('text=Which recordings do you want on the TV?')
    await page.waitForTimeout(600)
    assert.equal(await page.getAttribute('[data-choice="fresh"]', 'aria-checked'), 'true')
    await shot(page, 'e2e-bring-in')
    await click(page, 'delete-kept')
    await page.waitForSelector('text=Delete what was kept on 21 December 2026')
    await page.click('[data-answer="no"]')
    await page.waitForSelector('.modal', {state: 'detached'})
    await click(page, 'delete-kept')
    await page.click('.modal button[type="submit"]')
    await page.waitForSelector('[data-choice="restore-recordings"]', {state: 'detached'})
    await page.waitForTimeout(600)
    await click(page, 'bring-in')
    await page.waitForSelector('text=Finished', {timeout: 20000})
    const words = (await page.textContent('main')).replace(/\s+/g, ' ')
    assert.match(words, /Added ?32 Fetch recordings\./)
    assert.doesNotMatch(words, /Freetvbox recordings/)
  } finally {
    await close()
  }
})

test('old Fetch recordings: the typed word deletes them, Try again works, then the choice is gone',
  async () => {
    const {page, close} = await launch({FREETVBOX_FAKE_OLD_FETCH: '1', FREETVBOX_FAKE_FAIL: 'Delete the old'})
    try {
      await openManage(page)
      await page.click('[data-option="clear-fetch"]')
      await click(page, 'choose-clear-fetch')
      await page.waitForSelector('text=Delete the old Fetch recordings?')
      await click(page, 'bring-in-first')
      await page.waitForSelector('text=Which recordings do you want on the TV?')
      await click(page, 'back')
      await page.click('[data-option="clear-fetch"]')
      await click(page, 'choose-clear-fetch')
      await page.waitForSelector('text=Delete the old Fetch recordings?')
      await page.waitForTimeout(600)
      assert.equal(await page.isDisabled('[data-action="clear-fetch"]'), true)
      await page.fill('#erase-word', 'delete')
      await click(page, 'clear-fetch')
      await page.waitForSelector('text=Deleting the recordings stopped')
      await click(page, 'try-again')
      await page.waitForSelector('text=You got 707 GB back.', {timeout: 20000})
      await click(page, 'start-over')
      await openManage(page)
      await page.waitForSelector('[data-option="report"]')
      assert.equal(await page.$('[data-option="clear-fetch"]'), null)
    } finally {
      await close()
    }
  })

const commandsIn = async (file) => (await fs.readFile(file, 'utf8').catch(() => '')).split('\n')

const withCommandFile = async (work) => {
  const folder = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-commands-e2e-'))
  try {
    await work(path.join(folder, 'commands.txt'))
  } finally {
    await fs.rm(folder, {recursive: true, force: true})
  }
}

const runThroughBridge = (page, args) => page.evaluate((sent) => window.freetvbox.startRun(sent), args)

const findUsedDrive = async (page) => {
  await click(page, 'find')
  await page.waitForSelector('[data-host="192.0.2.40"]')
  await click(page, 'continue')
  await page.waitForSelector('text=Erase this hard drive?')
}

const ERASES = [['used', 'erase', 'ST1000DM010-2EP102'], ['used-fetch', 'erase anyway', 'WDC WD10EURX-63U']]

for (const [drive, word, model] of ERASES) {
  test(`erase a hard drive (${drive}): the word goes from the window to the command on the box`,
    () => withCommandFile(async (file) => {
      const {page, close} = await launch({FREETVBOX_FAKE_DRIVE: drive, FREETVBOX_FAKE_COMMANDS: file})
      try {
        await openServiceMode(page)
        await findUsedDrive(page)
        for (const wrong of ['', 'delete', word === 'erase' ? 'erase anyway' : 'erase']) {
          await page.fill('#erase-word', wrong)
          assert.equal(await page.isDisabled('[data-action="erase-drive"]'), true, wrong)
        }
        const {error} = await runThroughBridge(page, {host: '192.0.2.40', mac: '02:00:00:00:00:40',
          action: 'erase-drive', typed: 'delete'})
        assert.match(error.message, /word to erase the hard drive wasn.t typed/)
        assert.deepEqual(await commandsIn(file), [''])
        await page.reload()
        await openServiceMode(page)
        await findUsedDrive(page)
        await page.fill('#erase-word', word)
        await click(page, 'erase-drive')
        await page.waitForSelector('text=The erase stopped')
        const commands = await commandsIn(file)
        assert.ok(commands.includes('upload /tmp/freetvbox-drive/run.sh'))
        assert.equal(commands.filter((command) => command.includes(
          `run.sh erase 1953525168 '${model}' ${'a'.repeat(32)} `)).length, 1, commands.join('\n'))
      } finally {
        await close()
      }
    }))
}

test('old Fetch recordings: the word goes from the window to the command on the box',
  () => withCommandFile(async (file) => {
    const {page, close} = await launch({FREETVBOX_FAKE_OLD_FETCH: '1', FREETVBOX_FAKE_COMMANDS: file})
    const deletes = async () => (await commandsIn(file)).filter((command) =>
      /freetvbox-clear\/run\.sh clear /.test(command)).length
    try {
      await openManage(page)
      await page.click('[data-option="clear-fetch"]')
      await click(page, 'choose-clear-fetch')
      await page.waitForSelector('text=Delete the old Fetch recordings?')
      await page.fill('#erase-word', 'erase')
      assert.equal(await page.isDisabled('[data-action="clear-fetch"]'), true)
      const {error} = await runThroughBridge(page, {host: '192.0.2.52', mac: '02:00:00:00:00:52',
        action: 'clear-fetch', typed: 'erase'})
      assert.match(error.message, /word to delete the recordings wasn.t typed/)
      assert.equal(await deletes(), 0)
      await page.fill('#erase-word', 'delete')
      await click(page, 'clear-fetch')
      await page.waitForSelector('text=Deleting the recordings stopped')
      assert.equal(await deletes(), 1)
    } finally {
      await close()
    }
  }))

const clipboardOf = (app) => app.evaluate(({clipboard}) => clipboard.readText())

test('copy a report: no reply, try again, then the report is on the clipboard', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_REPORT: 'no-reply'})
  try {
    await app.evaluate(({clipboard}) => clipboard.writeText('before'))
    await openManage(page)
    await page.click('[data-option="report"]')
    await click(page, 'read-report')
    await page.waitForSelector('text=No reply from the box.')
    assert.equal(await clipboardOf(app), 'before')
    await page.waitForTimeout(600)
    await click(page, 'read-report')
    await page.waitForSelector('text=The report is ready')
    assert.match(await clipboardOf(app), /^```json\n[^]*"host": "192\.0\.2\.52"/)
    await click(page, 'copy-report')
    await page.waitForSelector('[data-action="copy-report"]:text("Copied")')
    await page.waitForSelector('[data-action="copy-report"]:text("Copy again")', {timeout: 5000})
    const folder = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-report-e2e-'))
    const file = path.join(folder, 'freetvbox-report.txt')
    const answerDialog = (answer) => app.evaluate(({dialog}, given) => {
      dialog.showSaveDialog = async (_window, options) => {
        globalThis.saveOptions = options
        return given
      }
    }, answer)
    await answerDialog({canceled: true, filePath: ''})
    await click(page, 'save-report')
    assert.match((await app.evaluate(() => globalThis.saveOptions)).defaultPath, /freetvbox-report\.txt$/)
    assert.match(await page.textContent('.notice'), /is copied/)
    await answerDialog({canceled: false, filePath: path.join(folder, 'gone', 'x.txt')})
    await click(page, 'save-report')
    await page.waitForSelector('text=The file couldn’t be saved.')
    await answerDialog({canceled: false, filePath: file})
    await click(page, 'save-report')
    await page.waitForSelector('text=Saved as')
    assert.match(await fs.readFile(file, 'utf8'), /^\{\n[^]*\}\n$/)
    await fs.rm(folder, {recursive: true})
    await click(page, 'toggle-report')
    assert.match(await page.textContent('.report-text'), /BOOT_HOOK done/)
    await click(page, 'back')
    assert.equal(await page.getAttribute('[data-option="report"]', 'aria-checked'), 'true')
  } finally {
    await close()
  }
})

test('copy a report: Back during the read leaves the clipboard alone', async () => {
  const {app, page, close} = await launch({FREETVBOX_FAKE_STEP_MS: '4000'})
  try {
    await app.evaluate(({clipboard}) => clipboard.writeText('before'))
    await openManage(page)
    await page.click('[data-option="report"]')
    await click(page, 'read-report')
    await page.waitForSelector('text=Reading the box')
    await page.waitForTimeout(600)
    await click(page, 'back')
    await page.waitForTimeout(4500)
    assert.equal(await clipboardOf(app), 'before')
    assert.match(await page.textContent('h1'), /is on this box/)
  } finally {
    await close()
  }
})

test('uninstall: keep them, then the last screen says what is where', async () => {
  const {page, close} = await launch()
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    await page.waitForSelector('text=Deletes 14 Freetvbox recordings for good.')
    await click(page, 'uninstall')
    await page.waitForSelector('text=Freetvbox is uninstalled', {timeout: 20000})
    const words = await page.textContent('main')
    assert.match(words, /are kept on the hard drive/)
    assert.match(words, /The saved password for this box and the downloaded game art are deleted\./)
    assert.match(await page.textContent('.exact-text'), /state$/)
    await shot(page, 'e2e-uninstalled')
  } finally {
    await close()
  }
})

test('uninstall: a box that gives no reply keeps its login, and Check again ends it', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OUTCOMES: 'silent,silent'})
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    await click(page, 'uninstall')
    await page.waitForSelector('text=No reply from the box yet', {timeout: 20000})
    await shot(page, 'e2e-no-reply')
    assert.doesNotMatch(await page.textContent('main'), /password/)
    await click(page, 'check-again')
    await page.waitForSelector('[data-action="check-again"]:not([disabled])')
    assert.match(await page.textContent('h1'), /No reply from the box yet/)
    await click(page, 'check-again')
    await page.waitForSelector('text=Freetvbox is uninstalled', {timeout: 20000})
    assert.match(await page.textContent('main'), /saved password for this box .*deleted/)
  } finally {
    await close()
  }
})

test('uninstall: a box that stops leads to Finish the uninstall', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OUTCOMES: 'stopped'})
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    await click(page, 'uninstall')
    await page.waitForSelector('text=A Fetch recording is missing.', {timeout: 20000})
    await shot(page, 'e2e-unfinished')
    await click(page, 'finish-uninstall')
    await page.waitForSelector('text=Freetvbox is uninstalled', {timeout: 20000})
  } finally {
    await close()
  }
})

test('stopped uninstall: with a second box, the list leads to Finish and never to an install',
  async () => {
    const {page, close} = await launch({FREETVBOX_FAKE_UNINSTALL: 'stopped'})
    try {
      await openManage(page)
      await page.click('[data-host="192.0.2.40"]')
      await click(page, 'continue')
      await page.waitForSelector('text=The last uninstall didn’t finish')
      assert.equal(await page.$('#overlay .modal'), null)
      await click(page, 'finish-uninstall')
      await page.waitForSelector('text=Freetvbox is uninstalled', {timeout: 20000})
      assert.match(await page.textContent('main'), /recordings and settings are deleted/)
    } finally {
      await close()
    }
  })

test('a double click on Next never starts an uninstall, an import or a finish', async () => {
  const doubleClick = (page, action) => page.dblclick(`[data-action="${action}"]`)
  const stays = async (page, heading) => {
    await page.waitForTimeout(700)
    assert.equal(await page.textContent('h1'), heading)
  }
  const {page, close} = await launch()
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await doubleClick(page, 'choose-uninstall')
    await stays(page, 'Uninstall Freetvbox?')
    await click(page, 'back')
    await page.click('[data-option="bring-in"]')
    await doubleClick(page, 'choose-bring-in')
    await stays(page, 'Bring in recordings or settings')
  } finally {
    await close()
  }
  const stopped = await launch({FREETVBOX_FAKE_UNINSTALL: 'stopped'})
  try {
    await openManage(stopped.page)
    await stopped.page.click('[data-host="192.0.2.40"]')
    await doubleClick(stopped.page, 'continue')
    await stays(stopped.page, 'The last uninstall didn’t finish')
  } finally {
    await stopped.close()
  }
})

test('two quick single clicks in one place do not start an uninstall', async () => {
  const {page, close} = await launch()
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await page.waitForTimeout(600)
    const {x, y, width, height} = await page.locator('[data-action="choose-uninstall"]').boundingBox()
    for (let count = 0; count < 2; count++) {
      await page.mouse.click(x + width / 2, y + height / 2, {clickCount: 1})
      await page.waitForTimeout(60)
    }
    await page.waitForTimeout(700)
    assert.equal(await page.textContent('h1'), 'Uninstall Freetvbox?')
  } finally {
    await close()
  }
})

test('while the app connects the field is off, one connection runs, and Cancel ends it', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_REACH_MS: '1200', FREETVBOX_FAKE_EMPTY: '1'})
  const submit = '[data-form="connect"] button[type="submit"]'
  const isOff = (selector) => page.isDisabled(selector)
  try {
    await openManage(page)
    await page.waitForSelector('text=No box with Freetvbox on this network.')
    await page.waitForSelector('body:not(.is-settling)')
    await page.fill('#address', '10.204.236.90')
    await page.press('#address', 'Enter')
    await page.waitForSelector('[data-action="cancel-connect"]')
    assert.equal(await page.inputValue('#address'), '10.204.236.90')
    assert.deepEqual(await Promise.all(['#address', submit, '[data-action="start-over"]',
      '[data-action="search"]'].map(isOff)), [true, true, true, true])
    assert.equal(await page.textContent(submit), 'Connecting…')
    await shot(page, 'e2e-connecting')
    await page.evaluate(() => document.querySelector('[data-form="connect"]')
      .dispatchEvent(new Event('submit', {bubbles: true, cancelable: true})))
    await click(page, 'cancel-connect')
    assert.equal(await isOff('[data-action="cancel-connect"]'), true)
    await page.waitForSelector('#address:not([disabled])')
    assert.equal(await page.$('#overlay .modal'), null)
    assert.match(await page.textContent('#address-notice'), /Click Connect to try again\./)
    assert.equal(await page.evaluate(() => document.activeElement.id), 'address')
    assert.equal(await page.inputValue('#address'), '10.204.236.90')
    await page.click(submit)
    await page.waitForSelector('text=Let the installer reach the box')
    assert.equal(await page.$eval('#view', (view) => view.inert), true)
    await page.click('[data-answer="no"]')
    await page.waitForSelector('#address:not([disabled])')
    assert.equal(await page.$eval('#view', (view) => view.inert), false)
    assert.equal(await page.evaluate(() => document.activeElement.id), 'address')
  } finally {
    await close()
  }
})

test('at the smallest window nothing moves while the app connects, and Cancel stays in its place',
  async () => {
    const {app, page, close} = await launch({FREETVBOX_FAKE_REACH_MS: '4000',
      FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_NEARBY: '1'})
    const boxOf = (selector) => page.locator(selector).boundingBox()
    const places = async () => [await boxOf('.where'), await boxOf('#address'),
      await boxOf('[data-form="connect"] [type="submit"]')]
    try {
      await app.evaluate(({BrowserWindow}) => BrowserWindow.getAllWindows()[0].setSize(1, 1))
      await page.waitForFunction(() => innerWidth <= 800)
      await getReady(page)
      await page.waitForSelector('text=Your box is on this network.')
      await page.waitForSelector('body:not(.is-settling)')
      await page.getByRole('textbox', {name: 'Type the IP address shown on the TV', exact: true}).fill('10.204.236.90')
      const before = await places()
      await page.press('#address', 'Enter')
      await page.waitForSelector('[data-action="cancel-connect"]')
      assert.deepEqual(await places(), before)
      assert.equal(await page.getByRole('textbox', {name: 'IP address from the TV', exact: true}).inputValue(),
        '10.204.236.90')
      assert.equal(await page.textContent('#spoken'), 'Connecting to the box…')
      const cancel = await boxOf('[data-action="cancel-connect"]')
      assert.equal(cancel.y, before[2].y)
      await click(page, 'cancel-connect')
      const cancelling = await boxOf('[data-action="cancel-connect"]')
      assert.deepEqual([cancelling.x, cancelling.y], [cancel.x, cancel.y])
      assert.deepEqual(await places(), before)
      await page.waitForSelector('#address:not([disabled])')
      await page.getByRole('textbox', {name: 'Type the IP address shown on the TV', exact: true}).waitFor()
    } finally {
      await close()
    }
  })

test('uninstall: Check again can be stopped too', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OUTCOMES: 'silent,endless'})
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    await click(page, 'uninstall')
    await click(page, 'check-again')
    await click(page, 'stop-waiting')
    await page.waitForSelector('text=You stopped the wait')
    await page.waitForSelector('[data-action="quit"]')
  } finally {
    await close()
  }
})

test('uninstall: Stop waiting leads to the look at the TV', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OUTCOMES: 'endless'})
  try {
    await openManage(page)
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    await click(page, 'uninstall')
    await click(page, 'stop-waiting')
    await page.waitForSelector('text=You stopped the wait')
  } finally {
    await close()
  }
})

test('no box found: the notice tells why, and a box back on Fetch adds one line', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_EMPTY: '1', FREETVBOX_FAKE_RETURNED: '1'})
  try {
    await openManage(page)
    await page.waitForSelector('text=No box with Freetvbox on this network.')
    await page.waitForSelector('text=Its saved password is deleted from this computer.')
    await shot(page, 'e2e-none')
    await click(page, 'start-over')
    await page.waitForSelector('.paths')
  } finally {
    await close()
  }
})

test('new computer: Bring in asks for the code from the TV first', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_NEW_COMPUTER: '1'})
  try {
    await openManage(page)
    await page.click('[data-option="bring-in"]')
    assert.equal(await page.$('#overlay .modal'), null)
    await click(page, 'choose-bring-in')
    await page.waitForSelector('text=Type the code from the TV')
    await page.fill('#overlay input', '123456')
    await page.click('#overlay button[type="submit"]')
    await page.waitForSelector('text=Which recordings do you want on the TV?')
    await click(page, 'back')
    await page.click('[data-option="uninstall"]')
    await click(page, 'choose-uninstall')
    assert.match(await page.textContent('main'), /only\s+the computer that installed Freetvbox/)
    await shot(page, 'e2e-confirm-paired')
  } finally {
    await close()
  }
})

test('the smallest window shows both paths and the footer without a scroll bar', async () => {
  const {app, page, close} = await launch()
  try {
    await app.evaluate(({BrowserWindow}) => BrowserWindow.getAllWindows()[0].setSize(1, 1))
    await page.waitForFunction(() => innerWidth <= 800)
    const {hidden, sides, footer} = await page.evaluate(() => {
      const main = document.querySelector('main')
      return {hidden: main.scrollHeight - main.clientHeight,
        sides: document.documentElement.scrollWidth - innerWidth,
        footer: document.querySelector('[data-action="command"]').textContent}
    })
    assert.deepEqual([hidden, sides, footer], [0, 0, 'Via the command line'])
    await shot(page, 'e2e-smallest')
  } finally {
    await close()
  }
})

const ticksOf = (page) => page.$$eval('[data-choice][aria-checked]', (rows) =>
  Object.fromEntries(rows.map((row) => [row.dataset.choice, row.getAttribute('aria-checked')])))

test('going back to Fetch: after the yes every button is off until the box restarts', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_FETCH_MS: '1500'})
  try {
    await goToConfirm(page)
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=Going back to Fetch…')
    for (const action of ['back', 'go-back-to-fetch', 'install']) {
      assert.equal(await page.isDisabled(`[data-action="${action}"]`), true, action)
    }
    await page.waitForSelector('text=The box is going back to Fetch')
  } finally {
    await close()
  }
})

test('a box with no memory setting goes back to Fetch, and the steps after it stay on the page', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: '1', FREETVBOX_FAKE_FETCH_MS: '1000'})
  const isOff = (action) => page.isDisabled(`[data-action="${action}"]`)
  const openBox = async () => {
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=Freetvbox can’t go on this box yet')
  }
  try {
    await getReady(page)
    await openBox()
    await click(page, 'back')
    await page.waitForSelector('text=Can’t install yet')
    await openBox()
    await click(page, 'copy-details')
    await page.waitForSelector('text=Copied')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.quiet')
    assert.equal(await isOff('go-back-to-fetch'), false)
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=Going back to Fetch…')
    for (const action of ['back', 'go-back-to-fetch']) assert.equal(await isOff(action), true, action)
    await page.waitForSelector('text=The box is going back to Fetch')
    await shot(page, 'e2e-older-box-back')
  } finally {
    await close()
  }
})

test('a box from PhoenixDVR goes back to Fetch with the button', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: 'phoenix'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=For PhoenixDVR, switch the box off')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=The box is going back to Fetch')
  } finally {
    await close()
  }
})

test('an older box with files of an earlier install says so, and goes back to Fetch', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: 'files'})
  try {
    await getReady(page)
    await page.waitForSelector('text=going back removes them.')
    await page.waitForSelector('text=It’s one of a few older boxes that can’t start Freetvbox.')
    await shot(page, 'e2e-older-box-files')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=The box is going back to Fetch')
  } finally {
    await close()
  }
})

test('a way back that fails says why, and the next try works', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: '1', FREETVBOX_FAKE_FETCH_FAIL: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=Freetvbox can’t go on this box yet')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=confirm that the box will start')
    await click(page, 'back')
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=Nothing was changed.')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=The box is going back to Fetch')
  } finally {
    await close()
  }
})

const finishTheUninstall = async (page) => {
  await page.waitForSelector('text=The last uninstall didn’t finish')
  assert.equal(await page.locator('text=An uninstall is waiting').count(), 0)
  await click(page, 'finish-uninstall')
  await page.waitForSelector('text=Freetvbox is uninstalled', {timeout: 20000})
}

const CUT = {FREETVBOX_FAKE_OLDER: 'files', FREETVBOX_FAKE_FETCH_CUT: '1'}

const cutTheWayBack = async (page) => {
  await getReady(page)
  await page.waitForSelector('text=going back removes them.')
  await click(page, 'go-back-to-fetch')
  await page.click('#overlay .btn.primary')
  await page.waitForSelector('text=confirm that the box will start')
}

test('an older box: the way back is cut, and a new search leads to the end of it', async () => {
  const {page, close} = await launch(CUT)
  try {
    await cutTheWayBack(page)
    await click(page, 'back')
    await click(page, 'search')
    await page.waitForSelector('text=Finish the uninstall')
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await finishTheUninstall(page)
  } finally {
    await close()
  }
})

test('an older box: the app is closed in the middle of the way back, and both ways in lead to the end of it', async () => {
  const home = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-installer-e2e-'))
  try {
    for (const flow of ['install', 'manage']) {
      const first = await launch({FREETVBOX_FAKE_OLDER: 'files', FREETVBOX_FAKE_FETCH_MS: '60000'}, home)
      try {
        await getReady(first.page)
        await click(first.page, 'go-back-to-fetch')
        await first.page.click('#overlay .btn.primary')
        await first.page.waitForSelector('text=Going back to Fetch…')
      } finally {
        await first.close()
      }
      const second = await launch({FREETVBOX_FAKE_OLDER: 'files', FREETVBOX_FAKE_UNINSTALL: 'waiting'}, home)
      try {
        if (flow === 'install') {
          await getReady(second.page)
          await second.page.click('[data-host="192.0.2.40"]')
          await click(second.page, 'continue')
        } else await openManage(second.page)
        await finishTheUninstall(second.page)
      } finally {
        await second.close()
      }
    }
  } finally {
    await fs.rm(home, {recursive: true, force: true})
  }
})

test('a box that starts Freetvbox still says that the uninstall waits for its restart', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_UNINSTALL: 'waiting'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=An uninstall is waiting for the box to restart.')
  } finally {
    await close()
  }
})

test('files that stay on the hard drive are named after the way back', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: 'files', FREETVBOX_FAKE_FILES_STAY: '1'})
  try {
    await getReady(page)
    await page.waitForSelector('text=going back removes them.')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=Some Freetvbox files couldn’t be removed')
    assert.equal(await page.locator('text=are still there').count(), 0)
  } finally {
    await close()
  }
})

test('Finish the install that needs a restart names Back and a new search, and that way works', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_UNREADY: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'carry-on')
    await page.waitForSelector('text=then click Back and search again.')
    await click(page, 'back')
    await click(page, 'search')
    await page.waitForSelector('[data-host="192.0.2.40"]:not([disabled])')
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'carry-on')
    await page.waitForSelector('text=Freetvbox is ready', {timeout: 20000})
  } finally {
    await close()
  }
})

test('a way back that changed other settings leaves the button off', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_OLDER: '1', FREETVBOX_FAKE_FETCH_CHANGED: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=We recommend going back to Fetch')
    await click(page, 'go-back-to-fetch')
    await page.click('#overlay .btn.primary')
    await page.waitForSelector('text=Leave the box on.')
    assert.equal(await page.isDisabled('[data-action="go-back-to-fetch"]'), true)
    assert.equal(await page.isDisabled('[data-action="back"]'), false)
  } finally {
    await close()
  }
})

test('a box with a new address replaces its old entry, and is the chosen one', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_MOVED: '1'})
  try {
    await goToConfirm(page)
    await click(page, 'back')
    await click(page, 'back-to-ready')
    await click(page, 'find')
    await page.waitForSelector('[data-host="192.0.2.41"]')
    assert.equal(await page.$('[data-host="192.0.2.40"]'), null)
    assert.equal(await page.getAttribute('[data-host="192.0.2.41"]', 'aria-checked'), 'true')
  } finally {
    await close()
  }
})

test('a typed address stays for one search, then goes when it is not found', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_MOVED: '1'})
  try {
    await getReady(page)
    await page.waitForSelector('[data-host="192.0.2.40"]')
    await click(page, 'show-address')
    await page.fill('#address', '192.0.2.45')
    await page.click('[type="submit"]')
    await page.waitForSelector('text=Install MightyBox on this box?')
    await click(page, 'back')
    const searchAgain = async () => {
      await click(page, 'search')
      await page.waitForSelector('[data-action="search"]:not([disabled])')
      return page.$('[data-host="192.0.2.45"]')
    }
    assert.ok(await searchAgain())
    assert.equal(await searchAgain(), null)
  } finally {
    await close()
  }
})

test('a stopped install is found again by the check, and Change my choices leads past it', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'other-way')
    await page.waitForSelector('text=Install MightyBox on this box?')
    await click(page, 'back')
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'carry-on')
    await page.waitForSelector('text=Freetvbox is ready', {timeout: 20000})
  } finally {
    await close()
  }
})

test('a box that gave no reply in the search loses that label once a check goes well', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_HUNG: '1', FREETVBOX_FAKE_HUNG_CHECKS: '1'})
  const row = '[data-host="192.0.2.40"]'
  try {
    await getReady(page)
    await page.click(row)
    assert.match(await page.textContent(row), /No reply from the box/)
    const mainButton = '[data-action="continue"]'
    assert.match(await page.textContent(mainButton), /Try again/)
    await page.click('[data-host="192.0.2.52"]')
    assert.match(await page.textContent(mainButton), /Continue/)
    assert.doesNotMatch(await page.textContent('main'), /didn’t answer in time/)
    await page.click(row)
    await page.waitForSelector('text=The box is on your network but didn’t answer in time. Click Try again.')
    await page.focus(mainButton)
    await page.keyboard.press('Enter')
    await page.waitForSelector('text=The box still didn’t answer.')
    assert.equal(await page.evaluate(() => document.activeElement.dataset.action), 'continue')
    await click(page, 'show-address')
    assert.doesNotMatch(await page.textContent('main'), /didn’t answer/)
    await page.click(row)
    await page.waitForSelector('text=The box still didn’t answer.')
    assert.match(await page.textContent(row), /No reply from the box/)
    await click(page, 'continue')
    await page.waitForSelector('text=Install Freetvbox on this box?')
    await click(page, 'back')
    await page.waitForSelector(row)
    assert.match(await page.textContent(row), /Ready to install/)
    assert.doesNotMatch(await page.textContent('main'), /No reply|didn’t answer/)
    assert.match(await page.textContent(mainButton), /Continue/)
  } finally {
    await close()
  }
})

test('a box that gives no reply again after the drive set-up never says Ready to install', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_HUNG: '1', FREETVBOX_FAKE_HUNG_CHECKS: '2',
    FREETVBOX_FAKE_DRIVE: 'empty'})
  const row = '[data-host="192.0.2.40"]'
  try {
    await getReady(page)
    await page.click(row)
    await click(page, 'continue')
    await click(page, 'toggle-drive')
    await click(page, 'set-up-drive')
    await page.waitForSelector('text=The box is on your network but didn’t answer in time.', {timeout: 20000})
    assert.match(await page.textContent(row), /No reply from the box/)
    await click(page, 'continue')
    await page.waitForSelector('text=Install Freetvbox on this box?')
  } finally {
    await close()
  }
})

test('a box with an unfinished install that hangs again at Change my choices gets a message', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_HUNG: '1', FREETVBOX_FAKE_HUNG_CHECKS: '2',
    FREETVBOX_FAKE_STOPPED_SERVICE: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'other-way')
    await page.waitForSelector('#page-notice >> text=Timed out')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'other-way')
    await page.waitForSelector('text=Install Freetvbox on this box?')
  } finally {
    await close()
  }
})

test('Finish the install shows the choices when Freetvbox is gone from the box, with the kept set first', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_SETTINGS_CAME: '1',
    FREETVBOX_FAKE_KEPT: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'carry-on')
    await page.waitForSelector('text=Install Freetvbox on this box?')
    assert.equal(await isChecked(page, 'last-install'), 'true')
  } finally {
    await close()
  }
})

test('Change my choices keeps the no of last time after the app opens again', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_SAID_NO: '1'})
  try {
    await getReady(page)
    await page.click('[data-host="192.0.2.40"]')
    await click(page, 'continue')
    await page.waitForSelector('text=The last install didn’t finish')
    await click(page, 'other-way')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.equal((await ticksOf(page))['import-recordings'], 'false')
  } finally {
    await close()
  }
})

test('ticks and source stay after Back for the same box, and another box starts afresh', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
  try {
    await goToConfirm(page)
    const first = await ticksOf(page)
    await page.click('[data-choice="fresh"]')
    await page.click('[data-choice="import-recordings"]')
    const changed = await ticksOf(page)
    assert.deepEqual([changed.fresh, changed['import-recordings']], ['true', 'false'])
    await click(page, 'back')
    await click(page, 'continue')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.deepEqual(await ticksOf(page), changed)
    await click(page, 'back')
    await click(page, 'show-address')
    await page.fill('#address', '192.0.2.45')
    await page.click('[type="submit"]')
    await page.waitForSelector('text=Install MightyBox on this box?')
    assert.deepEqual(await ticksOf(page), first)
  } finally {
    await close()
  }
})

test('a wrong code is asked again, and Cancel goes back to the choices', async () => {
  const {page, close} = await launch({FREETVBOX_FAKE_NEW_COMPUTER: '1'})
  try {
    await click(page, 'manage')
    await page.click('[data-option="bring-in"]')
    await click(page, 'choose-bring-in')
    await page.fill('[name="answer"]', '000000')
    await page.click('#overlay [type="submit"]')
    await page.waitForSelector('text=That code isn’t right. Try again.')
    await page.click('[data-answer="cancel"]')
    await page.waitForFunction(() => !document.querySelector('[data-action="choose-bring-in"]').disabled)
    assert.equal(await page.$('.notice.is-error'), null)
  } finally {
    await close()
  }
})

test('in a small window a tick brings the changed note into view, and a tall page shows its scroll bar',
  async () => {
    const {app, page, close} = await launch({FREETVBOX_FAKE_KEPT: '1'})
    try {
      await app.evaluate(({BrowserWindow}) => BrowserWindow.getAllWindows()[0].setContentSize(760, 640))
      await page.waitForFunction(() => innerWidth === 760)
      await goToConfirm(page)
      const bar = await page.evaluate(() => {
        const view = document.querySelector('#view')
        return {isTall: view.scrollHeight > view.clientHeight + 1, hasOwn: view.offsetWidth > view.clientWidth,
          flashes: document.querySelector('#scroll-hint').getAnimations().length}
      })
      assert.equal(bar.isTall, true)
      assert.equal(bar.flashes, bar.hasOwn ? 0 : 1)
      await app.evaluate(({BrowserWindow}) => BrowserWindow.getAllWindows()[0].webContents
        .insertCSS('main::-webkit-scrollbar { width: 0 }'))
      await click(page, 'back')
      await click(page, 'continue')
      await page.waitForSelector('text=Install MightyBox on this box?')
      const flash = await page.evaluate(() => {
        const hint = document.querySelector('#scroll-hint')
        const {top, right, height} = hint.getBoundingClientRect()
        const view = document.querySelector('#view').getBoundingClientRect()
        return {opacity: getComputedStyle(hint).opacity, isInView: top === view.top &&
          height < view.height && right > view.right - 12, count: hint.getAnimations().length}
      })
      assert.deepEqual(flash, {opacity: '1', isInView: true, count: 1})
      await shot(page, 'e2e-scroll-hint')
      await page.waitForFunction(() => !document.querySelector('#scroll-hint').getAnimations().length)
      assert.equal(await page.$eval('#scroll-hint', (hint) => getComputedStyle(hint).opacity), '0')
      await page.click('[data-choice="fetch"]')
      await page.waitForTimeout(600)
      await page.evaluate(() => {
        const tick = document.querySelector('[data-choice="import-parental"]')
        const view = document.querySelector('#view')
        view.scrollTop += tick.getBoundingClientRect().bottom - view.getBoundingClientRect().bottom
      })
      await page.click('[data-choice="import-parental"]')
      await page.waitForFunction(() => {
        const note = document.querySelector('.source-note')
        const view = document.querySelector('#view')
        return note && note.getBoundingClientRect().bottom <= view.getBoundingClientRect().bottom
      }, null, {timeout: 3000})
    } finally {
      await close()
    }
  })

test('packaged app opens its window without touching the network',
  {skip: !process.env.FREETVBOX_E2E_EXECUTABLE}, async () => {
    const home = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-installer-packaged-'))
    const app = await electron.launch({executablePath: process.env.FREETVBOX_E2E_EXECUTABLE,
      env: {...process.env, FREETVBOX_USER_DATA: path.join(home, 'user-data'),
        FREETVBOX_HOME: path.join(home, 'state')}})
    try {
      const page = await app.firstWindow()
      await page.waitForSelector('h1')
      assert.equal(await page.textContent('h1'), 'Freetvbox')
      assert.match(await page.textContent('#about-line'), /^MightyBox Installer \d+\.\d+\.\d+-mighty$/)
    } finally {
      await app.close()
      await fs.rm(home, {recursive: true, force: true})
    }
  })

test('Bring in says that the Fetch data can’t be read, with and without a last install', async () => {
  const unread = 'Some recordings or settings on the hard drive couldn’t be read. They stay where they are.'
  for (const kept of ['0', '1']) {
    const {page, close} = await launch({FREETVBOX_FAKE_KEPT: kept, FREETVBOX_FAKE_FETCH_UNREAD: '1'})
    try {
      await openManage(page)
      await page.click('[data-option="bring-in"]')
      await click(page, 'choose-bring-in')
      await page.waitForFunction((text) => document.body.textContent.replace(/\s+/g, ' ').includes(text), unread)
      assert.equal(await page.$('[data-action="bring-in"]') !== null, kept === '1')
    } finally {
      await close()
    }
  }
})
