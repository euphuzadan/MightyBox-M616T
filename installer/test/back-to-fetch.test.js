import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {TelnetError} from '../src/telnet.js'
import {goBackToFetch, NOT_CONFIRMED} from '../src/back-to-fetch.js'
import {canGoBackToFetch, offersWayBack, returnStateCommand} from '../src/fetch-return.js'

const MAC = '02:00:00:00:00:40'
const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const HOOKED = `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`
const IMPORTED = 'tmp/sda1/freetvbox/alpine/recordings/Imported'
const WITH_FILES = {installed: true, files: {'root/freetvbox/boot.sh': '',
  'root/freetvbox/pending': '', 'root/freetvbox/memconfig.original': STOCK}}

const pretendRoot = ({cmdline, files, isMounted}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'back-to-fetch-'))
  const all = {'proc/cmdline': cmdline, ...files,
    'proc/mounts': isMounted ? '/dev/sda1 /tmp/sda1 xfs rw 0 0\n' : ''}
  for (const [name, text] of Object.entries(all)) {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text)
  }
  return root
}

const pretendBox = ({runlevel = '4', memconfig = STOCK, installed = false, second = runlevel,
  isWriteLost = false, isMemconfigHit = false, hits = null, dropAt = null, folders = [], legacy = 'current', files = {}, isMounted = true,
  extra = {}, signs = '', cmdline = `rw runlevel=4 ${STOCK}\n`} = {}) => {
  const root = pretendRoot({cmdline, files, isMounted})
  folders.forEach((folder) => fs.mkdirSync(path.join(root, folder), {recursive: true}))
  const memory = memconfig === null ? {} : {MEMCONFIG: memconfig}
  const copies = [{RUNLEVEL: runlevel, ...memory, ...extra}, {RUNLEVEL: second, ...memory, ...extra}]
  const state = {copies, writes: [], restarts: 0, closed: 0}
  const run = async (command) => {
    if (command === returnStateCommand()) {
      const {status, stdout} = spawnSync('sh', ['-c', returnStateCommand({root})], {encoding: 'utf8'})
      return {code: status, output: stdout}
    }
    if (command.startsWith('while read -r device')) return {code: 0, output: signs}
    if (command.includes('/sys/class/net/eth0/address')) {
      return {code: 0, output: [MAC, '1.0.1832', cmdline.trim(), '4', 'x', '1',
        installed ? 'installed' : 'absent', legacy, 'current', '192.0.2.40'].join('\n@@\n')}
    }
    const [, copy] = /^strings \/dev\/mmcblk0p([12]) /.exec(command) ?? []
    if (copy) {
      return {code: 0, output: Object.entries(copies[copy - 1])
        .map(([name, value]) => `${name}=${value}`).join('\n')}
    }
    const [, name, value] = /-env (\w+) '([^']*)'/.exec(command) ?? []
    if (name) {
      state.writes.push([name, value])
      if (dropAt === 'write') throw new TelnetError('The box closed the session.', 'closed')
      if (!isWriteLost) copies.forEach((entry) => { entry[name] = value })
      hits?.forEach(([index, values]) => Object.assign(copies[index], values))
      if (isMemconfigHit) copies.forEach((entry) => { entry.MEMCONFIG = 'vmalloc=1m' })
      return {code: 0, output: 'congratulation, ok'}
    }
    if (command.includes('reboot') && dropAt === 'restart') {
      throw new TelnetError('The box closed the session.', 'closed')
    }
    if (command.includes('reboot')) state.restarts += 1
    return {code: 0, output: ''}
  }
  const shell = {run, close: () => { state.closed += 1 }}
  const found = {installed, cmdline: cmdline.trim(), legacyHome: legacy === 'legacy', legacyData: false}
  return {state, connect: async () => shell, isOffered: () => canGoBackToFetch({shell, found}),
    isOnConfirm: () => offersWayBack({shell, found: {...found, environment: copies[0]}})}
}

const DOCTOR = /If you see this again, run "freetvbox doctor <address>" and add its output to a bug report\.$/
const POWER_CYCLE = /^Switch the box off and on at the wall\./
const STAY_ON = /^Leave the box on\. Don't switch it off/
const stoppedBy = (reason, next = POWER_CYCLE) => ({message, advice, boxDetails}) => message === NOT_CONFIRMED &&
  reason.test(boxDetails[0]) && next.test(advice)

test('a stock box in Service Mode gets one setting for Fetch, then restarts', async () => {
  const {state, connect} = pretendBox()
  assert.deepEqual(await goBackToFetch({host: 'h', mac: MAC, connect}), {isRestarting: true})
  assert.deepEqual(state.writes, [['RUNLEVEL', '1']])
  assert.deepEqual(state.copies.map(({MEMCONFIG}) => MEMCONFIG), [STOCK, STOCK])
  assert.deepEqual([state.restarts, state.closed], [1, 1])
})

test('a box in Service Mode with the files of a stopped install gets the same one setting', async () => {
  const {state, connect, isOffered} = pretendBox(WITH_FILES)
  assert.equal(await isOffered(), true)
  await goBackToFetch({host: 'h', mac: MAC, connect})
  assert.deepEqual([state.writes, state.restarts], [[['RUNLEVEL', '1']], 1])
  assert.deepEqual(state.copies, Array(2).fill({RUNLEVEL: '1', MEMCONFIG: STOCK}))
})

const withFile = (name, text = '') => ({...WITH_FILES, files: {...WITH_FILES.files, [name]: text}})

for (const [name, options] of [
  ['that runs Freetvbox', {...WITH_FILES, cmdline: `rw runlevel=4 ${HOOKED}\n`}],
  ['that still has the hook in its start-up settings', {...WITH_FILES, memconfig: HOOKED}],
  ['with an unfinished uninstall', withFile('root/freetvbox/uninstall/requested')],
  ['whose Fetch recordings are in the Freetvbox folder', withFile(`${IMPORTED}/Harbour Street.ts`)],
  ['with a hard drive that isn\'t mounted', {...WITH_FILES, isMounted: false}],
  ['whose start-up setting isn\'t the saved one', withFile('root/freetvbox/memconfig.original', `${STOCK} x`)],
  ['with no saved start-up setting', {installed: true, files: {'root/freetvbox/boot.sh': ''}}],
  ['with the old folder', {...WITH_FILES, legacy: 'legacy'}]]) {
  test(`a box ${name} is neither offered the way back nor changed`, async () => {
    const {state, connect, isOffered} = pretendBox(options)
    assert.equal(await isOffered(), false)
    await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), ({advice}) => /^Nothing was changed\./.test(advice))
    assert.deepEqual([state.writes, state.restarts, state.closed], [[], 0, 1])
  })
}

const OLDER = {memconfig: null, cmdline: 'HYBROAD_7252 rw runlevel=4 HYBROAD_SECURE_BOOT\n'}
const goBack = ({connect}) => goBackToFetch({host: 'h', mac: MAC, connect})

test('a box that never had a memory setting gets the same one setting', async () => {
  const box = pretendBox(OLDER)
  assert.equal(await box.isOffered(), true)
  await goBack(box)
  assert.deepEqual([box.state.writes, box.state.restarts], [[['RUNLEVEL', '1']], 1])
  assert.deepEqual(box.state.copies, [{RUNLEVEL: '1'}, {RUNLEVEL: '1'}])
})

test('the Confirm page has no way back for a box whose memory setting went after the start', async () => {
  assert.equal(await pretendBox().isOnConfirm(), true)
  assert.equal(await pretendBox({memconfig: null}).isOnConfirm(), false)
})

test('files of an earlier install on a drive that is not mounted: nothing is written, and the advice says what to do', async () => {
  const box = pretendBox({...WITH_FILES, cmdline: OLDER.cmdline, memconfig: HOOKED, isMounted: false})
  for (const _time of ['first', 'second']) {
    await assert.rejects(goBack(box), ({message, advice}) => /can't read the hard drive/.test(message) &&
      /If the TV then shows the Service Mode screen, try again\. If you see this again, the hard drive may be failing/.test(advice))
  }
  assert.deepEqual([box.state.writes, box.state.restarts], [[], 0])
})

test('the command that the PhoenixDVR stop names sets the box to start Fetch', async () => {
  const {state, connect} = pretendBox({cmdline: OLDER.cmdline, extra: {STARTUP: 'usbdisk0:phoenix/start'}})
  await goBackToFetch({host: 'h', mac: MAC, connect})
  assert.deepEqual([state.writes, state.restarts], [[['RUNLEVEL', '1']], 1])
  assert.deepEqual(state.copies[0], {RUNLEVEL: '1', MEMCONFIG: STOCK, STARTUP: 'usbdisk0:phoenix/start'})
})

test('the button of the app changes nothing while the PhoenixDVR stick is in the box', async () => {
  for (const options of [{}, WITH_FILES, {cmdline: OLDER.cmdline, extra: {STARTUP: 'usbdisk0:phoenix/start'}}]) {
    const {state, connect} = pretendBox({...options, signs: 'PHOENIX_STICK'})
    await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), ({message, advice}) =>
      message === 'The PhoenixDVR USB stick is in the box.' && /^Nothing was changed\. Take the stick out/.test(advice))
    assert.deepEqual([state.writes, state.restarts, state.closed], [[], 0, 1])
  }
})

test('a box with unusual start-up settings gets a way to ask for help', async () => {
  const {connect} = pretendBox({...OLDER, memconfig: ''})
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), ({advice}) => DOCTOR.test(advice))
})

test('a second try on such a box writes nothing and only restarts it', async () => {
  const box = pretendBox(OLDER)
  await goBack(box)
  assert.equal(await box.isOffered(), true)
  await goBack(box)
  assert.deepEqual([box.state.writes, box.state.restarts, box.state.closed], [[['RUNLEVEL', '1']], 2, 2])
})

for (const [name, options] of [
  ['with an empty memory setting', {memconfig: ''}],
  ['whose start level is unknown in one copy', {second: '9'}],
  ['with a Freetvbox folder in its settings', {folders: ['root/freetvbox']}],
  ['with a Freetvbox folder on its hard drive', {folders: ['tmp/sda1/freetvbox']}],
  ['with the old folder', {legacy: 'legacy'}],
  ['that runs the Fetch software', {cmdline: 'HYBROAD_7252 rw runlevel=1 HYBROAD_SECURE_BOOT\n'}]]) {
  test(`an older box ${name} is neither offered the way back nor changed, twice`, async () => {
    const box = pretendBox({...OLDER, ...options})
    for (const closed of [1, 2]) {
      assert.equal(await box.isOffered(), false)
      await assert.rejects(goBack(box), ({advice}) => /^Nothing was changed\./.test(advice))
      assert.deepEqual([box.state.writes, box.state.restarts, box.state.closed], [[], 0, closed])
    }
  })
}

for (const [runlevel, second] of [['1', '4'], ['4', '1']]) {
  test(`a write that stopped at ${runlevel} and ${second} is finished by the next try`, async () => {
    const box = pretendBox({...OLDER, runlevel, second})
    assert.equal(await box.isOffered(), true)
    await goBack(box)
    assert.deepEqual([box.state.writes, box.state.restarts], [[['RUNLEVEL', '1']], 1])
    assert.deepEqual(box.state.copies, [{RUNLEVEL: '1'}, {RUNLEVEL: '1'}])
  })
}

test('copies that differ in another setting are still refused', async () => {
  const box = pretendBox({...OLDER, second: '1'})
  box.state.copies[1].KERNEL = '2'
  assert.equal(await box.isOffered(), false)
  await assert.rejects(goBack(box), ({advice}) => /^Nothing was changed\./.test(advice))
  assert.deepEqual([box.state.writes, box.state.restarts], [[], 0])
})

for (const [name, hits] of [
  ['another setting in both copies', [[0, {KERNEL: '2'}], [1, {KERNEL: '2'}]]],
  ['another setting in one copy', [[1, {KERNEL: '2'}]]],
  ['the memory setting in one copy', [[0, {MEMCONFIG: STOCK}]]]]) {
  test(`a write that changes ${name} never restarts the box, and no try after it says to switch it off`, async () => {
    const box = pretendBox({...OLDER, hits})
    await assert.rejects(goBack(box), (error) => error.code === 'settings-changed' &&
      stoppedBy(/changed/, STAY_ON)(error))
    assert.equal(box.state.restarts, 0)
    if (!hits[0][1].MEMCONFIG) return
    for (const _ of [1, 2]) await assert.rejects(goBack(box), ({advice}) => STAY_ON.test(advice))
    assert.deepEqual([box.state.writes.length, box.state.restarts], [1, 0])
  })
}

test('an older box whose write does not stick is not restarted, twice', async () => {
  const box = pretendBox({...OLDER, isWriteLost: true})
  for (const count of [1, 2]) {
    await assert.rejects(goBack(box), stoppedBy(/reads back differently/))
    assert.deepEqual([box.state.writes.length, box.state.restarts], [count, 0])
  }
})

test('an older box that gets a memory setting during the write is not restarted', async () => {
  const box = pretendBox({...OLDER, isMemconfigHit: true})
  await assert.rejects(goBack(box), stoppedBy(/changed/, STAY_ON))
  for (const _ of [1, 2]) await assert.rejects(goBack(box), ({advice}) => STAY_ON.test(advice))
  assert.equal(box.state.restarts, 0)
})

test('a connection that closes during the write says what to do, and the next try works', async () => {
  const cut = pretendBox({...OLDER, dropAt: 'write'})
  await assert.rejects(goBack(cut), ({advice}) => /^Switch the box off and on at the wall\./.test(advice))
  assert.deepEqual([cut.state.restarts, cut.state.closed], [0, 1])
  for (const runlevel of ['4', '1']) {
    const again = pretendBox({...OLDER, runlevel})
    assert.equal(await again.isOffered(), true)
    await goBack(again)
    assert.deepEqual([again.state.copies, again.state.restarts], [[{RUNLEVEL: '1'}, {RUNLEVEL: '1'}], 1])
  }
})

test('a connection that closes at the restart leaves the saved setting for the next start', async () => {
  const box = pretendBox({...OLDER, dropAt: 'restart'})
  for (const closed of [1, 2]) {
    assert.deepEqual(await goBack(box), {isRestarting: true})
    assert.deepEqual([box.state.writes, box.state.closed], [[['RUNLEVEL', '1']], closed])
    assert.deepEqual(box.state.copies, [{RUNLEVEL: '1'}, {RUNLEVEL: '1'}])
  }
})

test('a write that touches the other setting never restarts the box', async () => {
  const {state, connect} = pretendBox({...WITH_FILES, isMemconfigHit: true})
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), stoppedBy(/changed/, STAY_ON))
  assert.equal(state.restarts, 0)
})

for (const [name, options, mac] of [
  ['whose two copies differ', {second: '1'}], ['that is not in Service Mode', {runlevel: '1'}],
  ['with a changed start-up setting', {memconfig: `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`}],
  ['that is another one', {}, '02:00:00:00:00:41']]) {
  test(`a box ${name} is not changed`, async () => {
    const {state, connect} = pretendBox(options)
    await assert.rejects(goBackToFetch({host: 'h', mac: mac ?? MAC, connect}))
    assert.deepEqual([state.writes, state.restarts, state.closed], [[], 0, 1])
  })
}

test('a setting that reads back wrong never restarts the box', async () => {
  const {state, connect} = pretendBox({isWriteLost: true})
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect}), stoppedBy(/reads back differently/))
  assert.equal(state.restarts, 0)
})
