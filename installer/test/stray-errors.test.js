import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import {EventEmitter} from 'node:events'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {pathToFileURL} from 'node:url'
import {catchStrayErrors, isClosedReplyError} from '../src/stray-errors.js'

const fixture = new URL('./cli-fixture.js', import.meta.url)

const closedReply = (frame = 'Parser.finish (node:internal/deps/undici/undici:7433:9)') =>
  Object.assign(new Error('The expression evaluated to a falsy value:\n\n  assert(!this.paused)\n'), {
    code: 'ERR_ASSERTION', name: 'AssertionError', stack: 'AssertionError [ERR_ASSERTION]: The ' +
      `expression evaluated to a falsy value:\n\n  assert(!this.paused)\n\n    at ${frame}\n` +
      '    at Socket.onHttpSocketEnd (node:internal/deps/undici/undici:7872:34)'})

const catchOne = (error) => {
  const processEvents = new EventEmitter()
  const lines = []
  const stops = []
  catchStrayErrors({log: (line) => lines.push(line), onError: (stop) => stops.push(stop), processEvents})
  processEvents.emit('uncaughtException', error, 'uncaughtException')
  return {log: lines.join('\n'), stops}
}

test('only the known error of a closed reply is harmless', () => {
  assert.equal(isClosedReplyError(closedReply()), true)
  assert.equal(isClosedReplyError(closedReply('work (file:///app/main.mjs:3:1)')), false)
  assert.equal(isClosedReplyError(new TypeError('x')), false)
  assert.equal(isClosedReplyError(null), false)
})

test('the harmless error is in the log and stops nothing', () => {
  const {log, stops} = catchOne(closedReply())
  assert.match(log, /AssertionError ERR_ASSERTION\n\s+at Parser\.finish/)
  assert.match(log, /harmless/)
  assert.deepEqual(stops, [])
})

test('each other error is in the log with its words, and is passed on', () => {
  const error = new TypeError('list is not iterable')
  const {log, stops} = catchOne(error)
  assert.match(log, /Error \(uncaughtException\): TypeError\n\s+at /)
  assert.match(log, /list is not iterable/)
  assert.deepEqual(stops, [error])
  assert.deepEqual(catchOne('words').stops.map(({message}) => message), ['words'])
})

const runCli = (t, thrown) => {
  const home = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-stray-'))
  t.after(() => fs.rmSync(home, {recursive: true, force: true}))
  const preload = path.join(home, 'throw.mjs')
  fs.writeFileSync(preload, `setTimeout(() => { throw ${thrown} }, 700)\nsetTimeout(() => {}, 1200)\n`)
  const {status, stdout, stderr} = spawnSync(process.execPath,
    ['--import', pathToFileURL(preload).href, '--input-type=module', '-e',
      `import {runCli} from ${JSON.stringify(fixture.href)}; await runCli({dispatch: async () => {}})`,
      '--', 'test-cli', 'fingerprint'],
    {encoding: 'utf8', env: {...process.env, HOME: home, FREETVBOX_HOME: path.join(home, 'state')}})
  const logs = path.join(home, 'state', 'logs')
  return {status, shown: stdout + stderr,
    log: fs.readdirSync(logs).map((name) => fs.readFileSync(path.join(logs, name), 'utf8')).join('')}
}

test('the command line tool goes on after the harmless error and shows nothing of it', (t) => {
  const {status, shown} = runCli(t, `Object.assign(new Error('x'), {code: 'ERR_ASSERTION',
    stack: 'AssertionError\\n    at Parser.finish (node:internal/deps/undici/undici:7433:9)'})`)
  assert.equal(status, 0)
  assert.doesNotMatch(shown, /Parser|Stopped/)
})

test('the command line tool stops on another error with a plain line, and no stack', (t) => {
  const {status, shown} = runCli(t, "new TypeError('list is not iterable')")
  assert.equal(status, 1)
  assert.match(shown, /Stopped:.*list is not iterable/)
  assert.doesNotMatch(shown, /\n\s+at /)
})
