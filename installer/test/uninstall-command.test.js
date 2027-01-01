import {test} from 'node:test'
import {EventEmitter} from 'node:events'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {fileURLToPath, pathToFileURL} from 'node:url'
import {runUninstall} from '../src/uninstall-command.js'
import {rememberLogins} from '../src/made-files.js'

const UI_SOURCE = pathToFileURL(path.join(path.dirname(fileURLToPath(import.meta.url)),
  '../src/ui.js'))
const MAC = '0c:56:5c:8b:21:d4'
const FOLDER = '0c-56-5c-8b-21-d4'
const TARGET = {host: '192.168.1.40', kind: 'installed', mac: MAC, version: '0.133.0'}

const uiWith = ({canAnswer = true, interactive = canAnswer} = {}) => {
  const lines = []
  return {lines, info: (text) => lines.push(text), title: (text) => lines.push(text),
    warn: (text) => lines.push(text), canAnswer: () => canAnswer, interactive: () => interactive}
}

const newHome = () => {
  const home = fs.mkdtempSync(path.join(os.tmpdir(), 'uninstall-command-'))
  return {home, root: path.join(home, '.config', 'freetvbox')}
}

const saveFiles = ({root, names}) => {
  const folder = path.join(root, 'boxes', FOLDER)
  fs.mkdirSync(folder, {recursive: true})
  for (const name of names) {
    fs.mkdirSync(path.dirname(path.join(folder, name)), {recursive: true})
    fs.writeFileSync(path.join(folder, name), name)
  }
}

const run = ({ui = uiWith(), root = newHome().root, result = {mac: MAC, level: 'b'},
  during = () => {}, pairs = false, ...more}) =>
  runUninstall({ui, forgetInstall: async () => {}, logins: rememberLogins({root}), choose: async () => TARGET,
    readPayload: async () => ({manifest: {version: '0.133.0'}}), env: {},
    connect: async ({pair}) => pair({mac: MAC}), pair: async () => {},
    remove: async ({connect}) => {
      if (pairs) await connect({})
      await during()
      if (result instanceof Error) throw result
      return result
    }, ...more})

test('the choices of a stopped install go with an uninstall, and stay when nothing is uninstalled', async () => {
  const forgotten = async (result) => {
    const macs = []
    await run({result: {mac: MAC, ...result}, forgetInstall: async (mac) => macs.push(mac)})
    return macs
  }
  for (const result of [{level: 'a'}, {level: 'b', finished: true}]) assert.deepEqual(await forgotten(result), [MAC])
  for (const result of [{dryRun: true}, {cancelled: true}, {cancelledRequest: true}]) assert.deepEqual(await forgotten(result), [])
})

test('a login made by the uninstall goes away again, also after a failure', async () => {
  for (const result of [{mac: MAC, level: 'b'}, {cancelled: true}, new Error('stopped')]) {
    const {home, root} = newHome()
    const during = () => saveFiles({root, names: ['id_ed25519', 'id_ed25519.pub', 'known_hosts',
      'box.json']})
    await run({root, result, during, pairs: true}).catch(() => {})
    assert.deepEqual(fs.readdirSync(home), [])
  }
})

test('a settings copy that the person chose to keep stays without the login', async () => {
  const {root} = newHome()
  await run({root, pairs: true, result: {mac: MAC, level: 'a', keptCopy: '/copy'}, during: () =>
    saveFiles({root, names: ['id_ed25519', 'box.json', 'kept/2026/settings.txt']})})
  assert.deepEqual(fs.readdirSync(path.join(root, 'boxes', FOLDER)), ['kept'])
})

test('a login from the install stays, and the last lines say where it is', async () => {
  const {root} = newHome()
  saveFiles({root, names: ['id_ed25519', 'box.json']})
  fs.writeFileSync(path.join(root, 'installer-signing.pem'), 'a stand-in key')
  const ui = uiWith()
  await run({ui, root, pairs: true})
  assert.deepEqual(fs.readdirSync(path.join(root, 'boxes', FOLDER)), ['box.json', 'id_ed25519'])
  assert.ok(fs.existsSync(path.join(root, 'installer-signing.pem')))
  assert.ok(ui.lines.some((line) => line.includes(FOLDER) && /stopped uninstall needs it/.test(line)))
})

test('no terminal and no --yes stops before the network search', async () => {
  await assert.rejects(run({ui: uiWith({canAnswer: false}),
    choose: () => assert.fail('it searched')}), /needs an answer/)
})

test('a box with a newer Freetvbox is left alone', async () => {
  const choose = async () => ({...TARGET, version: '0.140.0'})
  const remove = () => assert.fail('it went on')
  const readNewest = async () => '0.140.0'
  await assert.rejects(run({choose, remove, readNewest}), (error) => /newer than this command/.test(error.message) &&
    /freetvbox update/.test(error.advice))
  await assert.rejects(run({choose, remove, readNewest, env: {FREETVBOX_RUN_ONCE: '1'}}),
    (error) => /newest uninstall command/.test(error.advice))
})

test('a box with a newer Freetvbox is left alone when the newest release is unknown', async () => {
  await assert.rejects(run({choose: async () => ({...TARGET, version: '0.140.0'}),
    remove: () => assert.fail('it went on'), readNewest: async () => null}), /newer than this command/)
})

test('a version above the newest release is another version, and the uninstall goes on', async () => {
  const removed = []
  await run({choose: async () => ({...TARGET, version: '2.0.0'}), readNewest: async () => '0.140.0',
    remove: async ({host}) => {
      removed.push(host)
      return {mac: MAC, level: 'b'}
    }})
  assert.deepEqual(removed, [TARGET.host])
})

test('the end says what the box does and what to do after "Uninstall stopped"', async () => {
  const ui = uiWith()
  await run({ui})
  const text = ui.lines.join('\n')
  assert.match(text, /starts the Fetch software\. This takes about 5 minutes\. Don't unplug it/)
  assert.match(text, /"Uninstall stopped", plug a network cable into the box and run this command again/)
})

test('a question with no answer ends with a failure and never in silence', () => {
  const program = `import {createUi} from '${UI_SOURCE}'
    process.stdin.isTTY = true
    createUi().ask('Go on? ').catch((error) => { console.log(error.message); process.exitCode = 1 })`
  const {status, stdout} = spawnSync(process.execPath, ['--input-type=module', '-e', program],
    {input: '', encoding: 'utf8'})
  assert.match(stdout, /No answer was typed\./)
  assert.equal(status, 1)
})

const TYPE_TWO_ANSWERS = `
import os, pty, sys
child, terminal = pty.fork()
if child == 0:
    os.execv(sys.argv[1], sys.argv[1:])
seen, answers = b"", [(b"First? ", b"one\\r"), (b"Second? ", b"two\\r")]
while True:
    try:
        data = os.read(terminal, 4096)
    except OSError:
        break
    if not data:
        break
    seen += data
    if answers and answers[0][0] in seen:
        os.write(terminal, answers.pop(0)[1])
os.waitpid(child, 0)
sys.stdout.write(seen.decode())
`

test('a second question shows each typed letter once',
  {skip: spawnSync('python3', ['-c', 'import pty']).status !== 0 && 'python3 is not here'}, () => {
    const program = `import {createUi} from '${UI_SOURCE}'
      const ui = createUi()
      for (const question of ['First? ', 'Second? ']) console.log('[' + await ui.ask(question) + ']')`
    const {stdout} = spawnSync('python3', ['-c', TYPE_TWO_ANSWERS, process.execPath,
      '--input-type=module', '-e', program], {encoding: 'utf8', timeout: 30000})
    const text = stdout.replace(/\x1b\[[\d;]*[A-Za-z]/g, '')
    assert.match(text, /\[one\]/)
    assert.match(text, /Second\? two[\r\n]/)
  })

test('the login of a box that another program installs meanwhile stays', async () => {
  const {root} = newHome()
  const other = path.join(root, 'boxes', '0c-56-5c-00-00-99')
  await run({root, pairs: true, during: () => {
    saveFiles({root, names: ['id_ed25519', 'box.json']})
    fs.mkdirSync(other, {recursive: true})
    fs.writeFileSync(path.join(other, 'box.json'), 'the only root password')
  }})
  assert.deepEqual(fs.readdirSync(path.join(root, 'boxes')), ['0c-56-5c-00-00-99'])
  assert.deepEqual(fs.readdirSync(other), ['box.json'])
})

test('with --yes, the box address is needed before any search', async () => {
  const ui = uiWith({interactive: false})
  const choose = () => assert.fail('it searched')
  for (const values of [{'delete-recordings': true}, {'keep-recordings': true}, {finish: true}]) {
    await assert.rejects(run({ui, choose, values}), /needs the box address/)
  }
  await run({ui, choose, values: {'delete-recordings': true}, address: TARGET.host,
    lookAt: async () => TARGET})
  await run({ui, values: {'dry-run': true}, result: {dryRun: true}})
})

test('--finish asks first when the search chose the box', async () => {
  const given = []
  const remove = async ({options}) => {
    given.push(options.askToFinish)
    return {cancelled: true}
  }
  await run({values: {finish: true}, remove})
  await run({values: {finish: true}, address: TARGET.host, lookAt: async () => TARGET, remove})
  assert.deepEqual(given.map(Boolean), [true, false])
})

test('a paired computer is told where a stopped uninstall can be finished', async () => {
  const {root} = newHome()
  const ui = uiWith()
  await run({ui, root, pairs: true, during: () => saveFiles({root, names: ['id_ed25519']})})
  assert.ok(ui.lines.some((line) => /on the computer that installed Freetvbox\.$/.test(line)))
  assert.ok(!ui.lines.some((line) => /run this command again/.test(line)))
  const stopped = uiWith()
  await run({ui: stopped, root, pairs: true, result: {cancelled: true}})
  assert.match(stopped.lines.join(' '), /still lists this computer/)
})

for (const [signal, code] of [['SIGINT', 130], ['SIGTERM', 143], ['SIGHUP', 129]]) {
  test(`${signal} deletes the new login, and points at the TV once the request has begun`, async () => {
    for (const started of [false, true]) {
      const {root} = newHome()
      const processEvents = Object.assign(new EventEmitter(), {exit: (given) => exits.push(given)})
      const exits = []
      const ui = uiWith()
      const remove = async ({connect, onStart}) => {
        await connect({})
        saveFiles({root, names: ['id_ed25519', 'box.json']})
        if (started) onStart()
        processEvents.emit(signal)
        assert.equal(fs.existsSync(path.join(root, 'boxes', FOLDER)), false)
        throw new Error('stopped')
      }
      await assert.rejects(run({ui, root, remove, processEvents}), /stopped/)
      assert.deepEqual(exits, [code])
      assert.equal(ui.lines.some((line) => /^Look at the TV/.test(line)), started)
      assert.equal(processEvents.listenerCount(signal), 0)
    }
  })
}

test('a result with no MAC address does not break the last lines', async () => {
  await run({result: {finished: true, level: 'b', mac: null}})
})

test('a stopped uninstall carries the line about the recordings, once the choice is known', async () => {
  const stopped = (level) => run({remove: async ({onLevel}) => {
    if (level) onLevel(level)
    throw new Error('stopped')
  }}).catch(({stoppedLine}) => stoppedLine)
  assert.deepEqual(await Promise.all(['a', 'c', 'b', null].map(stopped)),
    ['Your Fetch and Freetvbox recordings are safe.', 'Your Fetch and Freetvbox recordings are safe.',
      'Your Fetch recordings are safe.', undefined])
})

test('files that stay after a finished uninstall are told, and only then', async () => {
  for (const filesStay of [true, false]) {
    const ui = uiWith()
    await run({ui, result: {mac: MAC, level: 'a', finished: true, filesStay}})
    assert.equal(/Some Freetvbox files couldn’t be removed.*Fetch software doesn’t show them/.test(ui.lines.join('\n')), filesStay)
  }
})
