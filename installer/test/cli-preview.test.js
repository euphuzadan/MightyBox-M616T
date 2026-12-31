import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

// A preview entry point must work without installer modules, credentials or a payload.
const root = fs.mkdtempSync(path.join(os.tmpdir(), 'mightybox-cli-'))
after(() => fs.rmSync(root, {recursive: true, force: true}))
const bin = path.join(root, 'bin', 'freetvbox.js')
const metadata = path.join(root, 'package.json')
const home = path.join(root, 'state')
fs.mkdirSync(path.dirname(bin))
fs.copyFileSync(new URL('../bin/freetvbox.js', import.meta.url), bin)
fs.copyFileSync(new URL('../package.json', import.meta.url), metadata)
const {version} = JSON.parse(fs.readFileSync(metadata, 'utf8'))

const runFile = (file, ...args) => {
  const result = spawnSync(process.execPath, [file, ...args], {
    cwd: root, encoding: 'utf8', timeout: 10000,
    env: {...process.env, HOME: root, USERPROFILE: root, FREETVBOX_HOME: home,
      FREETVBOX_TEST_CONTAINER: '1', FREETVBOX_FAKE_BOX: '1', FREETVBOX_RELEASES: 'invalid'},
  })
  assert.ifError(result.error)
  assert.equal(fs.existsSync(home), false, 'the preview must not create installer state or logs')
  return result
}
const run = (...args) => runFile(bin, ...args)

test('test fixtures cannot serve as standalone installers', () => {
  const fixture = fileURLToPath(new URL('./cli-fixture.js', import.meta.url))
  const runner = fileURLToPath(new URL('./containers/cli.mjs', import.meta.url))
  const direct = runFile(fixture, 'install', '--yes')
  assert.equal(direct.status, 0, direct.stderr)
  assert.equal(direct.stdout, '')
  const container = runFile(runner, 'install', '--yes')
  assert.equal(container.status, 1)
  assert.match(container.stderr, /Expected a simulated box and a container test command/)
})

test('preview help and version are available offline without an installer', () => {
  for (const args of [[], ['--help'], ['-h'], ['help']]) {
    const {status, stdout, stderr} = run(...args)
    assert.equal(status, 0, stderr)
    assert.match(stdout, /MightyBox source preview/)
    assert.match(stdout, /All device commands are disabled/)
    assert.doesNotMatch(stdout, /freetvbox (install|uninstall|find|reset-pin)/)
  }
  for (const option of ['--version', '-v']) {
    const {status, stdout, stderr} = run(option)
    assert.equal(status, 0, stderr)
    assert.equal(stdout.trim(), version)
  }
})

test('the preview refuses all device commands even with test flags or mixed arguments', () => {
  const commands = ['find', 'check', 'install', 'status', 'uninstall', 'restore', 'start-fetch',
    'forget-kept', 'doctor', 'fingerprint', 'reset-pin', 'bring-in', 'delete-fetch-recordings',
    'import-fetch', 'import-recordings', 'update', 'unknown']
  const attempts = commands.map((name) => [name, '192.0.2.1', '--yes'])
  attempts.push(['find'], ['fingerprint'], ['install', '--help'], ['--version', 'restore'],
    ['--', 'uninstall'], ['start-fetch', '--dry-run'], ['--purge'])
  for (const args of attempts) {
    const {status, stdout, stderr} = run(...args)
    assert.equal(status, 1, args.join(' '))
    assert.equal(stdout, '')
    assert.match(stderr, /^MightyBox source preview\. All device commands are disabled\./)
    assert.doesNotMatch(stderr, /192\.0\.2\.1|\bat |freetvbox uninstall/)
  }
})
