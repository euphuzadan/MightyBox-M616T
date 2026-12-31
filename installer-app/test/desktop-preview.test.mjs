import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import {registerHooks} from 'node:module'
import {fileURLToPath} from 'node:url'
import {app, dialog, seen} from './pretend-electron.mjs'

const electron = new URL('./pretend-electron.mjs', import.meta.url).href
registerHooks({resolve: (specifier, context, next) => specifier === 'electron'
  ? {url: electron, shortCircuit: true}
  : next(specifier, context)})

test('desktop builds refuse payloads and invalid simulator versions before writing output', () => {
  const script = fileURLToPath(new URL('../scripts/bundle.mjs', import.meta.url))
  const refused = (args, env, expected) => {
    const {status, stderr} = spawnSync(process.execPath, ['--permission', '--allow-fs-read=*', script, ...args],
      {encoding: 'utf8', env: {...process.env, ...env}})
    assert.equal(status, 1, stderr)
    assert.match(stderr, expected)
  }
  refused([], {FREETVBOX_PAYLOAD_MODULE: 'missing.js'}, /disabled in the MightyBox source preview/)
  for (const VERSION of ['1.0.15', '1.0.12345-mighty']) {
    refused(['--no-payload'], {VERSION}, /at most 15 characters/)
  }
})

test('the source preview stops before desktop setup unless explicitly simulating in development', async () => {
  const notices = []
  dialog.showErrorBox = (title, message) => notices.push({title, message})
  app.requestSingleInstanceLock = () => assert.fail('Desktop setup started')

  delete process.env.FREETVBOX_FAKE_BOX
  await import('../src/main.js?ordinary')
  app.isPackaged = true
  process.env.FREETVBOX_FAKE_BOX = '1'
  await import('../src/main.js?packaged')

  assert.equal(seen.quits, 2)
  assert.equal(seen.handlers.size, 0)
  assert.equal(notices.length, 2)
  for (const {title, message} of notices) {
    assert.match(title, /MightyBox source preview/)
    assert.match(message, /device management are disabled/)
  }
})
