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
const SIZES = [{width: 320, height: 640}, PHONE, {width: 768, height: 1024}, DESKTOP]
const SMALLEST_TEXT = 13
const shots = process.env.DEVELOPER_SHOTS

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
const options = {skip, concurrency: false}
const children = []
let work
let browser
let box

const introAlreadyPlayed = () => {
  const now = new Date()
  const day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, '0'),
    String(now.getDate()).padStart(2, '0')].join('-')
  localStorage.setItem('freetvbox.introPlayedOn', day)
  sessionStorage.setItem('freetvbox.introPlayed', '1')
}

const asOnAnHttpPage = ({works}) => {
  Object.defineProperty(Navigator.prototype, 'clipboard', {get: () => undefined})
  window.copies = []
  document.execCommand = (command) => {
    const field = document.activeElement
    if (command === 'copy' && works) window.copies.push(field.value)
    return works
  }
}

const startBox = async () => {
  const mock = await startMock({readyMs: 60000, env: {MOCK_AGENTS: 'on'}})
  children.push(mock.child)
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  const token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({readyMs: 60000, args: ['--data', data, '--disk', work,
    '--recordings-root', path.join(work, 'root'), '--tvheadend-port', String(mock.tvheadendPort),
    '--freetvboxd-port', String(mock.freetvboxdPort)]})
  children.push(web.child)
  const base = `http://127.0.0.1:${web.port}`
  const daemon = `http://127.0.0.1:${mock.freetvboxdPort}`
  const {status} = await fetch(`${base}/api/v1/agents`,
    {headers: {Authorization: `Bearer ${token}`}})
  return {token, base, daemon, relayed: status !== 404,
    set: async (query) => (await fetch(`${daemon}/mock/agents?${query}`)).json()}
}

const relayAgents = (context) => context.route(/\/api\/v1\/agents/, async (route) => {
  const request = route.request()
  const {pathname} = new URL(request.url())
  const answer = await fetch(`${box.daemon}${pathname.replace('/api/v1', '')}`,
    {method: request.method(), body: request.postData() ?? undefined})
  await route.fulfill({status: answer.status, contentType: 'application/json',
    body: await answer.text()})
})

const open = async (route, {viewport = PHONE, copyWorks = true} = {}) => {
  const phone = viewport.width < 1024
  const context = await browser.newContext({viewport, deviceScaleFactor: 2, isMobile: phone,
    hasTouch: phone})
  await context.addCookies([{name: 'ftb_token', value: box.token, url: `${box.base}/`}])
  await context.addInitScript(introAlreadyPlayed)
  await context.addInitScript(asOnAnHttpPage, {works: copyWorks})
  if (!box.relayed) await relayAgents(context)
  const page = await context.newPage()
  page.setDefaultTimeout(10000)
  const problems = []
  const words = []
  page.on('pageerror', (error) => problems.push(error.message))
  page.on('console', (message) => words.push(message.text()))
  await waitForPorts()
  await page.goto(`${box.base}/#${route}`)
  return {context, page, problems, words, close: () => context.close()}
}

const shot = async (page, name, more = {}) => {
  if (!shots) return
  await page.evaluate(() => Promise.all(document.getAnimations()
    .filter((one) => one instanceof CSSTransition).map((one) => one.finished.catch(() => {}))))
  await page.screenshot({path: path.join(shots, `${name}.png`), ...more})
}

const titled = (page, wanted) =>
  page.locator('#settings-title').filter({hasText: new RegExp(`^${wanted}$`)}).waitFor()

const button = (page, name) => page.getByRole('button', {name, exact: true})

const toastSays = (page, words) => page.locator('#toast').filter({hasText: words}).waitFor()

const makeKey = async (page, name) => {
  await page.getByLabel('Name', {exact: true}).fill(name)
  await button(page, 'Make a key').click()
  await titled(page, 'Connect the app')
  await button(page, 'Other apps').click()
  const [key] = (await page.locator('.code-text').nth(2).textContent()).match(/ftb_agent_\w+/)
  await button(page, 'Claude Code').click()
  return key
}

const hiddenFrom = async (page, key) => {
  const places = await page.evaluate(() => JSON.stringify([location.href, document.title,
    history.state, {...localStorage}, {...sessionStorage}, document.cookie]))
  assert.ok(!places.includes(key))
}

const layoutProblems = (page, smallest) => page.evaluate((least) => {
  const main = document.querySelector('main.view:not([hidden])')
  const found = []
  if (document.documentElement.scrollWidth > innerWidth) found.push('the page scrolls sideways')
  const blocks = [...main.querySelectorAll('h1, h2, p, li, .button, .side-tab, .index-row-label')]
    .filter((node) => node.checkVisibility() && node.textContent.trim())
  for (const node of blocks) {
    const words = []
    const walker = document.createTreeWalker(node, NodeFilter.SHOW_TEXT)
    while (walker.nextNode()) {
      for (const match of walker.currentNode.data.matchAll(/[^\s\u00a0]+/g)) {
        const range = document.createRange()
        range.setStart(walker.currentNode, match.index)
        range.setEnd(walker.currentNode, match.index + match[0].length)
        words.push(range.getBoundingClientRect())
      }
    }
    const last = words.at(-1)
    const onLastLine = words.filter((box) => box.bottom > last.top + 4).length
    const stacked = words.length === 2 && node.matches('.side-tab')
    if (words.length > 1 && onLastLine === 1 && last.top > words[0].bottom - 4 && !stacked) {
      found.push(`lone last word: ${node.textContent.trim()}`)
    }
    if (parseFloat(getComputedStyle(node).fontSize) < least) found.push(`small: ${node.textContent}`)
    if (node.scrollWidth > node.clientWidth + 1 && node.clientWidth) {
      found.push(`cut: ${node.textContent.trim()}`)
    }
  }
  return found
}, smallest)

before(async () => {
  if (skip) return
  if (shots) fs.mkdirSync(shots, {recursive: true})
  work = fs.mkdtempSync(path.join(os.tmpdir(), 'developer-view-'))
  box = await startBox()
  browser = await playwright.webkit.launch()
})

after(async () => {
  await browser?.close()
  for (const child of children) child.kill()
  if (work) fs.rmSync(work, {recursive: true, force: true, maxRetries: 5})
})

test('System has a Developer row that opens the three parts', options, async () => {
  await box.set('enabled=1&count=2')
  const {page, problems, close} = await open('settings/system')
  const row = page.locator('.settings-links a[data-page="developer"]')
  await row.filter({hasText: 'MCP on'}).waitFor()
  await row.scrollIntoViewIfNeeded()
  await shot(page, 'W1-system')
  await row.click()
  await titled(page, 'Developer')
  assert.equal(await page.textContent('#settings-back-label'), 'System')
  const parts = await page.locator('#developer .index-row').evaluateAll((rows) => rows
    .map((one) => [...one.querySelectorAll('span')].map((span) => span.textContent)))
  assert.deepEqual(parts, [['SSH access', 'Off'], ['MCP server', 'On'], ['HTTP API', '']])
  await shot(page, 'W2-developer')
  await page.getByRole('link', {name: 'SSH access'}).click()
  await titled(page, 'SSH access')
  await page.getByText('turn on SSH access on the TV first').waitFor()
  await shot(page, 'ssh-access')
  assert.deepEqual(problems, [])
  await close()
})

test('the old address opens SSH access', options, async () => {
  const {page, close} = await open('settings/developer-access')
  await titled(page, 'SSH access')
  assert.equal(await page.evaluate(() => location.hash), '#settings/ssh-access')
  assert.equal(await page.textContent('#settings-back-label'), 'Developer')
  await close()
})

test('HTTP API has the address, the reference and the guide', options, async () => {
  const {page, problems, close} = await open('settings/http-api')
  await titled(page, 'HTTP API')
  await button(page, 'Copy the address').click()
  await toastSays(page, 'Address copied')
  assert.deepEqual(await page.evaluate(() => window.copies), [`${box.base}/api/v1/`])
  assert.equal(await page.getByRole('link', {name: 'Open the Freetvbox guide'}).getAttribute('href'),
    'https://furey.github.io/freetvbox/http-api')
  await page.locator('#toast').waitFor({state: 'hidden'})
  await shot(page, 'W3-http-api')
  await page.getByRole('link', {name: 'Open the reference'}).click()
  await page.waitForURL('**/api#web-app')
  assert.equal(await page.title(), 'MightyBox web app API')
  assert.equal(await page.textContent('#api-intro h1'), 'MightyBox web app API')
  await page.click('[data-spec="freetvboxd"]')
  await page.waitForURL('**/api#freetvboxd')
  assert.equal(await page.title(), 'MightyBox daemon API')
  assert.equal(await page.textContent('#api-intro h1'), 'MightyBox daemon API')
  assert.deepEqual(problems, [])
  await close()
})

test('MCP server says how to turn it on while it is off', options, async () => {
  await box.set('enabled=0&count=0')
  const {page, problems, close} = await open('settings/mcp-server')
  await page.getByText('Turn it on on the TV first').waitFor()
  assert.equal(await button(page, 'Make a key').count(), 0)
  await shot(page, 'W4-mcp-off')
  assert.deepEqual(problems, [])
  await close()
})

test('a key shows once, copies on an http page, and is gone after Done', options, async () => {
  await box.set('enabled=1&count=0')
  const {page, problems, words, close} = await open('settings/mcp-server')
  await button(page, 'Make a key').waitFor()
  assert.equal(await page.getByRole('heading', {name: 'Keys', exact: true}).count(), 0)
  const key = await makeKey(page, 'Claude Code on my laptop')
  await hiddenFrom(page, key)
  assert.equal(await page.evaluate(() => scrollY), 0)
  await shot(page, 'W7-claude-code', {fullPage: true})
  await button(page, 'Copy the command').focus()
  await page.keyboard.press('Enter')
  await toastSays(page, 'Command copied')
  const host = new URL(box.base).host
  assert.deepEqual(await page.evaluate(() => window.copies), ['claude mcp add --scope user ' +
    `--transport http freetvbox http://${host}/mcp --header "Authorization: Bearer ${key}"`])
  assert.equal(await page.evaluate(() => document.activeElement.textContent), 'Copy the command')
  assert.equal(await page.locator('body > textarea').count(), 0)
  await page.locator('#toast').waitFor({state: 'hidden'})
  await button(page, 'Claude Desktop').click()
  assert.equal(await button(page, 'Claude Desktop').getAttribute('aria-pressed'), 'true')
  await shot(page, 'W8-claude-desktop', {fullPage: true})
  await button(page, 'Copy the settings').click()
  const copied = JSON.parse(await page.evaluate(() => window.copies.at(-1)))
  assert.equal(copied.mcpServers.freetvbox.env.AUTH_HEADER, `Bearer ${key}`)
  await page.locator('#toast').waitFor({state: 'hidden'})
  await button(page, 'Other apps').click()
  await shot(page, 'W9-other-apps', {fullPage: true})
  for (const name of ['address', 'header name', 'header value', 'settings']) {
    await button(page, `Copy the ${name}`).click()
  }
  assert.deepEqual((await page.evaluate(() => window.copies)).slice(2, 5),
    [`http://${host}/mcp`, 'Authorization', `Bearer ${key}`])
  await button(page, 'Done').click()
  await titled(page, 'MCP server')
  await page.getByText('Claude Code on my laptop').waitFor()
  assert.ok(!(await page.content()).includes(key))
  await page.goForward()
  await titled(page, 'MCP server')
  await page.waitForFunction(() => location.hash === '#settings/mcp-server')
  assert.ok(!(await page.content()).includes(key))
  assert.ok(!words.join().includes(key))
  assert.deepEqual(problems, [])
  await close()
})

test('the key is gone when the page is left or loaded again', options, async () => {
  await box.set('enabled=1&count=0')
  const {page, problems, close} = await open('settings/mcp-server')
  const first = await makeKey(page, 'Left')
  await page.locator('#tabs a[data-view="recordings"]').click()
  await page.locator('#view-recordings').waitFor()
  assert.ok(!(await page.content()).includes(first))
  await page.goBack()
  await titled(page, 'MCP server')
  const second = await makeKey(page, 'Loaded again')
  await waitForPorts()
  await page.reload()
  await titled(page, 'MCP server')
  await page.getByText('Loaded again').waitFor()
  assert.ok(!(await page.content()).includes(second))
  await hiddenFrom(page, second)
  assert.deepEqual(problems, [])
  await close()
})

test('a copy that fails selects the text on the page', options, async () => {
  await box.set('enabled=1&count=0')
  const {page, close} = await open('settings/mcp-server', {copyWorks: false})
  const sent = page.waitForRequest((request) => request.method() === 'POST')
  const key = await makeKey(page, 'Jose\u0301')
  assert.equal((await sent).postDataJSON().name, 'Jos\u00e9')
  await button(page, 'Copy the command').click()
  await toastSays(page, 'Select the command, then copy it.')
  const selected = await page.evaluate(() => getSelection().toString())
  assert.ok(selected.startsWith('claude mcp add') && selected.includes(key))
  await shot(page, 'copy-fallback')
  await close()
})

test('Remove asks first, and works with the keyboard', options, async () => {
  await box.set('enabled=1&count=2')
  const {page, problems, close} = await open('settings/mcp-server', {viewport: DESKTOP})
  await page.getByText('Last used today, 7:20pm').waitFor()
  await page.getByText('Never used').waitFor()
  const trash = button(page, 'Remove Claude Desktop')
  await trash.focus()
  await page.keyboard.press('Enter')
  await page.getByText('Remove Claude Desktop?').waitFor()
  await page.keyboard.press('Escape')
  await page.locator('#confirm').waitFor({state: 'hidden'})
  assert.equal(await page.locator('#mcp-server .episode').count(), 2)
  await trash.focus()
  await page.keyboard.press('Enter')
  await page.locator('#confirm[open]').waitFor()
  await page.locator('#confirm-action').focus()
  await page.keyboard.press('Enter')
  await toastSays(page, 'Key removed')
  assert.equal(await page.locator('#mcp-server .episode').count(), 1)
  await page.getByLabel('Name', {exact: true}).fill('Keyboard')
  await page.keyboard.press('Enter')
  await titled(page, 'Connect the app')
  assert.match(await page.evaluate(() => document.activeElement.textContent), /shows only once/)
  assert.deepEqual(problems, [])
  await close()
})

test('the list and the question look as approved', options, async () => {
  await box.set('enabled=1&count=2&delete_allowed=0')
  const {page, close} = await open('settings/mcp-server')
  await page.getByText('Last used today, 7:20pm').waitFor()
  await page.getByText('Deleting recordings is off.').waitFor()
  await shot(page, 'W5-mcp-on', {fullPage: true})
  await button(page, 'Remove Claude Desktop').click()
  await page.getByText('Its key stops working at once.').waitFor()
  await shot(page, 'W6-remove')
  await page.locator('#confirm-keep').click()
  await box.set('delete_allowed=1')
  await waitForPorts()
  await page.reload()
  await page.getByText('What AI apps can do').waitFor()
  assert.equal(await page.getByText('Deleting recordings is off.').count(), 0)
  await box.set('delete_allowed=0')
  await close()
})

test('each refusal says why, and no key page opens', options, async () => {
  await box.set('enabled=1&count=2')
  const {context, page, problems, close} = await open('settings/mcp-server')
  const attempt = async (name, words) => {
    await page.getByLabel('Name', {exact: true}).fill(name)
    await button(page, 'Make a key').click()
    await toastSays(page, words)
    assert.equal(await page.evaluate(() => location.hash), '#settings/mcp-server')
  }
  await attempt('  ', 'Type a name first.')
  await attempt('claude code', 'A key with this name exists.')
  await attempt('Freetvbox', 'Choose another name.')
  await box.set('count=16')
  await attempt('One more', 'This box has 16 keys.')
  await context.route('**/api/v1/agents', (route) => route.abort())
  await attempt('No network', "Can't reach MightyBox.")
  assert.equal(await page.inputValue('#agent-name'), 'No network')
  await context.unroute('**/api/v1/agents')
  if (!box.relayed) await relayAgents(context)
  await box.set('enabled=0')
  await attempt('Off now', 'Turn it on on the TV first.')
  await page.getByText('What it does').waitFor()
  assert.deepEqual(problems, [])
  await close()
})

test('a box with no answer shows the problem', options, async () => {
  await box.set('failing=1')
  const {page, close} = await open('settings/mcp-server')
  await page.locator('#mcp-server').getByText('The box is busy. Try again.').waitFor()
  await box.set('failing=0')
  await close()
})

test('no lone last word, small text or cut text at each width', options, async () => {
  const found = []
  const check = async (page, name, viewport) => {
    const problems = await layoutProblems(page, SMALLEST_TEXT)
    found.push(...problems.map((problem) => `${name} at ${viewport.width}: ${problem}`))
    await shot(page, `${viewport.width}-${name}`, {fullPage: true})
  }
  for (const viewport of SIZES) {
    await box.set('enabled=0&count=2')
    const {page, close} = await open('settings/mcp-server', {viewport})
    await page.getByText('What it does').waitFor()
    await check(page, 'off', viewport)
    await box.set('enabled=1')
    await waitForPorts()
    await page.goto(`${box.base}/#settings/developer`)
    await titled(page, 'Developer')
    await check(page, 'developer', viewport)
    await waitForPorts()
    await page.goto(`${box.base}/#settings/http-api`)
    await titled(page, 'HTTP API')
    await check(page, 'http-api', viewport)
    await waitForPorts()
    await page.goto(`${box.base}/#settings/mcp-server`)
    await button(page, 'Make a key').waitFor()
    assert.ok(await page.locator('#settings-back').isVisible())
    await check(page, 'on', viewport)
    await makeKey(page, `Laptop ${viewport.width}`)
    for (const name of ['Claude Code', 'Claude Desktop', 'Other apps']) {
      await button(page, name).click()
      await check(page, name.toLowerCase().replace(' ', '-'), viewport)
    }
    await close()
  }
  assert.deepEqual(found, [])
})
