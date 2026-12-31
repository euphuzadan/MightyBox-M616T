import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {showOwnership, cliOwnershipLines, OWNERSHIP_TITLE, appBackToFetchParts} from '../src/ownership.js'

const makeUi = () => {
  const said = []
  return {said, title: (text) => said.push(`# ${text}`), info: (text) => said.push(text),
    line: () => said.push('')}
}

test('the CLI prints the three ownership lines under a title', () => {
  const ui = makeUi()
  showOwnership({ui})
  assert.equal(ui.said[0], `# ${OWNERSHIP_TITLE}`)
  assert.deepEqual(ui.said.slice(1, 4), cliOwnershipLines)
  assert.match(ui.said[1], /^The box is yours: you bought it, or your internet provider let you keep it\./)
  assert.match(ui.said[2], /^Your Fetch account is closed, not just paused or suspended\./)
})

test('the CLI line about going back names the real uninstall command', () => {
  const [, , back] = cliOwnershipLines
  assert.match(back, /To go back to Fetch at any time, run: freetvbox uninstall <address>$/)
  const usage = fs.readFileSync(new URL('./cli-fixture.js', import.meta.url), 'utf8')
  assert.ok(usage.includes('freetvbox uninstall <address>'))
})

test('the install plan prints the ownership lines for a stock box only', () => {
  const source = fs.readFileSync(new URL('../src/install.js', import.meta.url), 'utf8')
  assert.match(source, /if \(!facts\.installed\) showOwnership\(\{ui\}\)/)
})

test('no words of the installer call it an app', () => {
  assert.match(appBackToFetchParts.before, /open this installer, click$/)
  assert.equal(OWNERSHIP_TITLE, 'Is this box yours to change?')
})
