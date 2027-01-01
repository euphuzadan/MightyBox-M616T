import {test} from 'node:test'
import assert from 'node:assert/strict'
import {chooseUninstallTarget, uninstallTargetAt, labelBoxes, isNewerVersion}
  from '../src/uninstall-target.js'
import {boxLine, boxRow} from '../src/find-words.js'
import {TelnetError} from '../src/telnet.js'

const MAC = '0c:56:5c:8b:21:d4'
const INSTALLED = {host: '192.168.1.40', kind: 'installed', mac: MAC, version: '0.133.0'}
const STOPPED = {host: '192.168.1.41', kind: 'service-mode', banner: 'freetvbox-21d4 login:'}
const ROUTER = {host: '192.168.1.1', kind: 'service-mode', banner: 'router login:'}
const KNOWN = [{mac: MAC, rootPassword: 'right'}, {mac: '0c:56:5c:00:00:02', rootPassword: 'other'}]

const refused = () => Object.assign(new Error('refused'), {code: 'auth'})

const network = ({password, state = '', readBoxes = async () => KNOWN} = {}) => {
  const tried = []
  return {tried, readBoxes, readMac: async () => null, open: async ({host, passwordFor}) => {
    const prompt = [STOPPED, ROUTER].find((found) => found.host === host)?.banner || ''
    const sent = password === undefined ? undefined : await passwordFor(prompt)
    tried.push([host, sent])
    if (sent !== password) throw refused()
    return {run: async () => ({code: 0, output: state}), close: () => tried.push('closed')}
  }}
}

const uiWith = (...answers) => {
  const lines = []
  return {lines, answers, step: async (label, action) => action(), info: (text) => lines.push(text),
    warn: (text) => lines.push(text), interactive: () => true, ask: async () => answers.shift()}
}

const stoppedState = `mac ${MAC}\ninstalled yes\nrequested b 1765000000\nstarted yes\nstate complete`

test('one box with Freetvbox is found with no address', async () => {
  const ui = uiWith()
  const target = await chooseUninstallTarget({ui, find: async () => [INSTALLED], ...network()})
  assert.equal(target.host, INSTALLED.host)
  assert.deepEqual(ui.lines, [`Found Freetvbox 0.133.0 at 192.168.1.40 (MAC ${MAC})`])
})

test('a stopped uninstall is found with the saved login and told apart from Service Mode', async () => {
  const access = network({password: 'right', state: stoppedState})
  const ui = uiWith()
  const target = await chooseUninstallTarget({ui, find: async () => [STOPPED], ...access})
  assert.deepEqual([target.kind, target.uninstall, target.level, target.mac],
    ['unfinished', 'stopped', 'b', MAC])
  assert.match(ui.lines[0], /unfinished uninstall at 192\.168\.1\.41/)
  assert.equal(access.tried.at(-1), 'closed')
})

const waitingState = (start) => `mac ${MAC}\nrunning start ${start}\ninstalled yes\nrequested a 1765000000\n` +
  'started no\nstate complete'

test('an uninstall that waits for a start that never comes can be finished from the list', async () => {
  const shown = async (start) => (await labelBoxes({boxes: [STOPPED],
    ...network({password: 'right', state: waitingState(start)})}))[0].uninstall
  assert.equal(await shown('rw runlevel=4 HYBROAD_SECURE_BOOT'), 'stopped')
  assert.equal(await shown('rw runlevel=4 vmalloc=380m bmem=768m@1279m'), 'waiting')
})

test('a saved password goes only to the box that it belongs to', async () => {
  const access = network({password: 'none of them'})
  await labelBoxes({boxes: [STOPPED, ROUTER], ...access})
  assert.deepEqual(access.tried, [[STOPPED.host, 'right']])
})

test('a stopped uninstall whose login is on another computer still counts as found', async () => {
  const target = await chooseUninstallTarget({ui: uiWith(), find: async () => [STOPPED, ROUTER],
    ...network({password: 'x', readBoxes: async () => []})})
  assert.equal(target.host, STOPPED.host)
  assert.equal(target.locked, true)
})

test('a locked box carries what this computer knows of its installer and its uninstall', async () => {
  const known = {mac: MAC, installedFrom: 'Lounge-iMac', uninstallRequested: '2026-12-20T00:00:00Z'}
  const labelled = async (boxes) => (await labelBoxes({boxes: [STOPPED],
    ...network({password: 'x', readBoxes: async () => boxes})}))[0]
  const {locked, installedFrom, isUninstallKnown} = await labelled([known])
  assert.deepEqual([locked, installedFrom, isUninstallKnown], [true, 'Lounge-iMac', true])
  assert.equal((await labelled([])).installedFrom, undefined)
  assert.equal((await labelled([{...known, mac: '0c:56:5c:00:99:99'}])).isUninstallKnown, undefined)
})

test('two boxes get a numbered list, and a wrong number is asked again', async () => {
  const ui = uiWith('7', '', '2')
  const other = {...INSTALLED, host: '192.168.1.50', mac: '0c:56:5c:00:00:02'}
  const target = await chooseUninstallTarget({ui, find: async () => [INSTALLED, other], ...network()})
  assert.equal(target.host, '192.168.1.50')
  assert.match(ui.lines[2], /^2\. Freetvbox 0\.133\.0 at 192\.168\.1\.50 \(MAC /)
})

test('two boxes and no terminal stop with the address advice', async () => {
  const ui = {...uiWith(), interactive: () => false}
  const other = {...INSTALLED, host: '192.168.1.50', mac: '0c:56:5c:00:00:02'}
  await assert.rejects(chooseUninstallTarget({ui, find: async () => [INSTALLED, other],
    ...network()}), (error) => /More than one/.test(error.message) && /address/.test(error.advice))
})

test('no box: Enter looks again, and a typed address is used', async () => {
  const searches = [[], [ROUTER], []]
  const ui = uiWith('', 'not an address!', '192.168.1.77')
  const target = await chooseUninstallTarget({ui, find: async () => searches.shift(),
    probe: async () => null, ...network({password: 'x'})})
  assert.deepEqual(target, {host: '192.168.1.77', kind: null})
  assert.equal(searches.length, 1)
  assert.ok(ui.lines.some((line) => /the TV shows Freetvbox/.test(line)))
  assert.ok(ui.lines.some((line) => /Fetch software, Freetvbox is already gone/.test(line)))
  assert.ok(ui.lines.some((line) => line.startsWith('192.168.1.1 asks for a login')))
})

test('a Service Mode box without Freetvbox is named and not offered', async () => {
  const ui = uiWith('192.168.1.40')
  const target = await chooseUninstallTarget({ui, probe: async () => INSTALLED,
    find: async () => [{host: '192.168.1.60', kind: 'service-mode', banner: 'M616T login:'}],
    ...network({state: `mac ${MAC}\nstate complete`})})
  assert.equal(target.host, '192.168.1.40')
  assert.ok(ui.lines.some((line) =>
    line === 'The box at 192.168.1.60 is in Service Mode and has no Freetvbox.'))
})

test('a box that hangs is never said to have no Freetvbox', async () => {
  const ui = uiWith('192.168.1.40')
  await chooseUninstallTarget({ui, probe: async () => INSTALLED, readBoxes: async () => [], readMac: async () => null,
    find: async () => [{host: '192.168.1.60', kind: 'service-mode', banner: 'M616T login:'}],
    open: async ({host}) => { if (host === '192.168.1.60') throw new TelnetError('Timed out', 'timeout') }})
  assert.ok(ui.lines.includes('The box at 192.168.1.60 didn’t answer in time. Press Enter to look again. If it still ' +
    'doesn’t answer, switch the box off and on at the wall, wait 2 minutes, then press Enter.'))
  assert.doesNotMatch(ui.lines.join(' '), /has no Freetvbox/)
})

test('no box and no terminal stop with a failure', async () => {
  await assert.rejects(chooseUninstallTarget({ui: {...uiWith(), interactive: () => false},
    find: async () => [], ...network()}), /No Freetvbox box found/)
})

test('a typed address of a stopped uninstall is told apart too', async () => {
  const target = await uninstallTargetAt({host: STOPPED.host, probe: async () => STOPPED,
    ...network({password: 'right', state: stoppedState})})
  assert.equal(target.kind, 'unfinished')
})

test('versions compare as numbers, and an unknown version is never newer', () => {
  assert.equal(isNewerVersion('0.133.0', '0.99.9'), true)
  assert.equal(isNewerVersion('0.99.9', '0.133.0'), false)
  assert.equal(isNewerVersion('0.133.0', '0.133.0'), false)
  assert.equal(isNewerVersion(undefined, '0.133.0'), false)
  assert.equal(isNewerVersion('dev', '0.133.0'), false)
})

test('other devices are left alone when a Freetvbox box has answered', async () => {
  const access = network({password: 'x'})
  await labelBoxes({boxes: [INSTALLED, ROUTER], ...access})
  assert.deepEqual(access.tried, [])
  await labelBoxes({boxes: [ROUTER], ...access})
  assert.equal(access.tried.length, 1)
})

test('a device that was not read is named, with its address, before the box is used', async () => {
  const stock = {host: '192.168.1.60', kind: 'service-mode', banner: 'M616T login:'}
  const ui = uiWith()
  const target = await chooseUninstallTarget({ui, find: async () => [INSTALLED, stock], ...network()})
  assert.equal(target.host, INSTALLED.host)
  assert.match(ui.lines[0], /at 192\.168\.1\.60, asks for a login\. .*run this command again with that address/)
  const quiet = uiWith()
  await chooseUninstallTarget({ui: quiet, find: async () => [INSTALLED], ...network()})
  assert.equal(quiet.lines.length, 1)
})

test('the address of a half-uninstalled box with its stock name finds the uninstall', async () => {
  const stock = {host: '192.168.1.60', kind: 'service-mode', banner: 'M616T login:'}
  const target = await uninstallTargetAt({host: stock.host, probe: async () => stock,
    ...network({state: stoppedState})})
  assert.equal(target.uninstall, 'stopped')
})

test('a device that is probably not a Fetch box gets no second login', async () => {
  const other = {...ROUTER, isOther: true}
  const [found] = await labelBoxes({boxes: [other], readBoxes: async () => [],
    open: async () => assert.fail('a login was sent')})
  assert.equal(found.unread, true)
})

test('a box that takes the login and then hangs does not hold the search for a minute', async () => {
  const limits = []
  const open = async () => ({close: () => {}, run: async (_command, {timeoutMs} = {}) => {
    limits.push(timeoutMs)
    throw new TelnetError('Timed out', 'timeout')
  }})
  const [found] = await labelBoxes({boxes: [STOPPED], readBoxes: async () => [], open, readMac: async () => null})
  assert.equal(found.kind, 'service-mode')
  assert.deepEqual(limits, [15000])
  assert.equal(found.isHung, true)
  assert.match(boxRow(found)[1], /^Service Mode \(no reply from the box\)/)
  assert.equal(boxLine(found), 'The box at 192.168.1.41 didn’t answer in time. Run this command again. If it still ' +
    'doesn’t answer, switch the box off and on at the wall, wait 2 minutes, then run it again.')
  const atLogin = await labelBoxes({boxes: [STOPPED], readBoxes: async () => [], readMac: async () => null,
    open: async ({timeoutMs}) => {
      limits.push(timeoutMs)
      throw new TelnetError('Timed out', 'timeout')
    }})
  assert.equal(limits.at(-1), 15000)
  assert.equal(atLogin[0].isHung, true)
})
