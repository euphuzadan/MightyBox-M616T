import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import net from 'node:net'
import {spawn, spawnSync} from 'node:child_process'
import {STOCK, INSTALLED, makeBox, write, writeTool}
  from './uninstall-fixtures.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'old-boot-program-'))
const {namesSettingCommand} = await import('../src/boot-facts.js')
const {BACK_IN_SERVICE_MODE, NOT_ANSWERING, ON_THE_NETWORK, whereIsBox} =
  await import('../src/back-in-service-mode.js')
const {makeFailureReport} = await import('../src/failure-report.js')
const {returnStateCommand} = await import('../src/fetch-return.js')
const {checkBox, failTrial, notBack, readApart, trialStopped} = await import('../src/install.js')
const {skipsMemorySetting} = await import('../src/memconfig.js')
const {StepError} = await import('../src/ui.js')
const {START_ID_COMMAND} = await import('../src/restart-asked.js')
const {saveBoxState} = await import('../src/state.js')
const {openShell} = await import('../src/telnet.js')
const {setClockCommand} = await import('../src/uninstall.js')

const MAC = '0c:56:5c:00:00:01'
const SERIAL = '709070001234'
const USED = `HYBROAD_7252 rw runlevel=4 ${STOCK} HYBROAD_SECURE_BOOT`
const HOOKED = `HYBROAD_7252 rw runlevel=4 ${INSTALLED} HYBROAD_SECURE_BOOT`
const SKIPPED = 'HYBROAD_7252 rw runlevel=4 HYBROAD_SECURE_BOOT'
const OLD_SKIPPED = 'HYBROAD_7250 rw runlevel=4 HYBROAD_PARTITION'

const boxWith = ({cmdline, memconfig, isNamed = false, cannotRead = false, installed = false, original = '',
  mac = MAC, runlevel = '4', signs = '', startId = '', isMounted = true, extra = ''}) => {
  const commands = []
  const setting = memconfig === null ? extra : `\nMEMCONFIG=${memconfig}${extra}`
  const answers = [
    ['{ echo "@@copy1"', `@@copy1\nBOARDSN=${SERIAL}${setting}\n@@cmdline\n${cmdline}\n@@boltsum\n` +
      '0f7a624290b1969cf09548e21618073d'],
    [namesSettingCommand(), cannotRead ? '' : isNamed ? 'NAMED' : 'NOT_NAMED'],
    [returnStateCommand(), `service-mode\n${isMounted ? 'mounted\n' : ''}${installed ? 'home\n' : ''}${installed ? 'ours\n' : ''}original=${original}\ncomplete`],
    ['cat /sys/class/net/eth0/address; echo', [mac, 'Version 1.0.2167', cmdline, '4', '', '1',
      installed ? 'installed' : 'absent', 'current', 'current', '10.1.2.3/8'].join('\n@@\n')],
    ['strings /dev/mmcblk0p', `RUNLEVEL=${runlevel}\nBOLT_VERSION=1.05.915${setting}`],
    ['dd if=/dev/mmcblk0p3', ['M616T', 'brcm,bcm7439b0', '0000000 162 122 000 000', 'v1.05',
      'Version 1.0.2167'].join('\n@@\n')],
    ['cat /root/freetvbox/memconfig.original', original],
    ['while read -r device', signs],
    [START_ID_COMMAND, startId],
    ['[ -b /dev/sda1 ]', 'present'],
    ["grep ' /tmp/sda1 '", 'xfs'],
    ['df -k /tmp/sda1', '/dev/sda1 976000000 1 500000000 1% /tmp/sda1'],
    ["grep ' /root '", 'ext4'],
  ]
  return {commands, host: '10.1.2.3', close: () => {}, run: async (command) => {
    commands.push(command)
    return {code: 0, output: answers.find(([start]) => command.startsWith(start))?.[1] ?? ''}
  }}
}

const stopOf = (shell) => checkBox({shell}).then(() => null, (error) => error)

const wroteNothing = ({commands}) => commands.every((command) =>
  !/-env|touch|\bdd\b[^;]* of=|reboot/.test(command))

for (const [name, facts] of [
  ['the installed boxes of the doctor reports', {cmdline: HOOKED, memconfig: INSTALLED,
    installed: true, original: STOCK}],
  ['the 1.0.1296 report, with the setting put back by an unfinished install', {cmdline: HOOKED, memconfig: STOCK,
    installed: true, original: STOCK}],
  ['a first install from Service Mode', {cmdline: USED, memconfig: STOCK}],
  ['a first install on the other board name', {cmdline: `HYBROAD_7250 rw runlevel=4 HYBROAD_PARTITION ${STOCK}`,
    memconfig: STOCK}],
  ['our value saved, but not started yet', {cmdline: USED, memconfig: INSTALLED, installed: true, original: STOCK}],
  ['a value rewritten since the start', {cmdline: USED, memconfig: 'bmem=900m@2099m vmalloc=400m'}],
  ['words in another order and case', {cmdline: 'rw BMEM=768m@1279m VMALLOC=380m runlevel=4', memconfig: STOCK}],
  ['one media memory word', {cmdline: 'HYBROAD_7252 rw runlevel=4 vmalloc=380m bmem=768m@1279m HYBROAD_SECURE_BOOT',
    memconfig: STOCK}],
  ['the kernel address of an early build', {cmdline: `rw runlevel=4 ${STOCK} ip=10.0.0.89::10.0.0.88:255.0.0.0::eth0:off`,
    memconfig: STOCK}]]) {
  test(`the check lets through ${name}`, async () => {
    const shell = boxWith(facts)
    assert.equal(await stopOf(shell), null)
    assert.ok(!shell.commands.includes(namesSettingCommand()))
  })
}

for (const cmdline of [SKIPPED, OLD_SKIPPED]) {
  for (const [name, facts] of [['the setting of the maker', {memconfig: STOCK}],
    ['our value from an earlier install', {memconfig: INSTALLED, installed: true, original: STOCK}]]) {
    test(`a box that starts with "${cmdline}" stops with ${name}, and nothing is written`, async () => {
      const shell = boxWith({cmdline, ...facts})
      const error = await stopOf(shell)
      assert.equal(error.message, 'Freetvbox can\'t go on this box yet (MEMCONFIG boot setting).')
      assert.match(error.advice, /^Nothing was changed\. .*"freetvbox start-fetch 10\.1\.2\.3"/)
      assert.deepEqual(error.olderBox, {mac: MAC, ...(facts.installed && {hasFiles: true})})
      assert.ok(error.boxDetails.includes('Memory words of the running start: none'))
      assert.ok(error.boxDetails.some((line) => line.includes('checksum 0f7a624290b1969cf09548e21618073d')))
      assert.doesNotMatch(error.boxDetails.join('\n'), new RegExp(SERIAL))
      assert.ok(wroteNothing(shell))
    })
  }
}

test('a PhoenixDVR start-up setting alone never stops a box that uses its memory setting', async () => {
  const shell = boxWith({cmdline: USED, memconfig: `${STOCK}\nSTARTUP=usbdisk0:phoenix/start`})
  const facts = await checkBox({shell})
  assert.equal(facts.phoenix.startUpSetting, true)
  assert.equal(facts.original, STOCK)
  assert.ok(shell.commands.every((command) => !/-env |reboot/.test(command)))
})

test('a box with no setting at all keeps the stop it had', async () => {
  const error = await stopOf(boxWith({cmdline: SKIPPED, memconfig: null}))
  assert.match(error.message, /have no memory setting \(MEMCONFIG\)/)
  assert.deepEqual(error.olderBox, {mac: MAC})
})

test('a saved copy of the setting does not let a box through that has none and does not use one', async () => {
  const mac = '0c:56:5c:00:00:02'
  await saveBoxState({mac, state: {mac, originalMemconfig: STOCK}})
  const shell = boxWith({cmdline: SKIPPED, memconfig: null, mac})
  const error = await stopOf(shell)
  assert.match(error.message, /have no memory setting \(MEMCONFIG\)/)
  assert.deepEqual(error.olderBox, {mac, hadSetting: true})
  assert.ok(wroteNothing(shell))
})

const RESTART_FIRST = 'Freetvbox can\'t go on this box until it restarts (MEMCONFIG boot setting).'

const PHOENIX_START = '\nSTARTUP=usbdisk0:phoenix/start'
const PHOENIX_STOP = 'This box started without its memory setting (MEMCONFIG), and it has a PhoenixDVR start-up setting.'

const PHOENIX_ADVICE = new RegExp('^Nothing was changed\\. .*To use PhoenixDVR again, .*put its USB stick back.*' +
  'To go back to the Fetch software, leave the stick out and run "freetvbox start-fetch 10\\.1\\.2\\.3"\\.')

for (const [name, setting, extra, mac] of [
  ['', '', {}, '0c:56:5c:00:00:04'],
  [' with the start-up setting of PhoenixDVR', PHOENIX_START, {}, '0c:56:5c:00:00:03'],
  [' with the start-up setting of PhoenixDVR and files of an earlier install', PHOENIX_START,
    {installed: true, original: STOCK}, '0c:56:5c:00:00:05']]) {
  test(`a box${name} that names the setting but starts without it is asked for one restart, then gets the last stop`, async () => {
    const facts = {cmdline: SKIPPED, memconfig: `${STOCK}${setting}`, isNamed: true, mac, ...extra}
    for (const _time of ['first', 'again without a restart']) {
      const error = await stopOf(boxWith({...facts, startId: 'start-1'}))
      assert.equal(error.message, RESTART_FIRST)
      assert.match(error.advice, /^Nothing was changed\. Switch the box off and on at the wall\./)
    }
    const shell = boxWith({...facts, startId: 'start-2'})
    const error = await stopOf(shell)
    assert.equal(error.message, setting ? PHOENIX_STOP
      : 'Freetvbox can\'t go on this box yet (MEMCONFIG boot setting).')
    assert.deepEqual(error.olderBox, {mac, ...(extra.installed && {hasFiles: true}), ...(setting && {isPhoenix: true})})
    assert.doesNotMatch(error.advice, setting ? /We recommend/ : /PhoenixDVR/)
    if (setting) assert.match(error.advice, PHOENIX_ADVICE)
    assert.ok(error.boxDetails.length > 5 && wroteNothing(shell))
    assert.equal(await stopOf(boxWith({cmdline: USED, memconfig: STOCK, mac})), null)
    assert.equal((await stopOf(boxWith({...facts, startId: 'start-3'}))).message, RESTART_FIRST)
  })
}

test('files of an earlier install and a drive that cannot be read: a restart, then help, and no page for older boxes', async () => {
  const facts = {cmdline: SKIPPED, memconfig: INSTALLED, installed: true, original: STOCK}
  const shell = boxWith({...facts, isMounted: false})
  const error = await stopOf(shell)
  assert.equal(error.message, 'The installer can\'t read the hard drive of this box.')
  assert.match(error.advice, /^Nothing was changed\. .*Wait until the TV shows Service Mode, then run install again\. If you see this again/)
  assert.equal(error.olderBox, undefined)
  assert.ok(error.boxDetails.length > 5 && wroteNothing(shell))
  assert.deepEqual((await stopOf(boxWith(facts))).olderBox, {mac: MAC, hasFiles: true})
})

test('the PhoenixDVR stop names the way to Fetch only when the box can take it', async () => {
  const error = await stopOf(boxWith({cmdline: SKIPPED, memconfig: `${INSTALLED}${PHOENIX_START}`, installed: true,
    original: STOCK, isMounted: false}))
  assert.equal(error.message, PHOENIX_STOP)
  assert.equal(error.olderBox, null)
  assert.match(error.advice, /To use PhoenixDVR again/)
  assert.doesNotMatch(error.advice, /start-fetch/)
})

test('a box from PhoenixDVR with no memory setting at all gets the PhoenixDVR stop, and the stick comes first', async () => {
  const facts = {cmdline: SKIPPED, memconfig: null, extra: PHOENIX_START}
  const shell = boxWith(facts)
  const error = await stopOf(shell)
  assert.equal(error.message, PHOENIX_STOP)
  assert.deepEqual(error.olderBox, {mac: MAC, isPhoenix: true})
  assert.match(error.advice, PHOENIX_ADVICE)
  const stick = boxWith({...facts, signs: 'PHOENIX_STICK'})
  const withStick = await stopOf(stick)
  assert.equal(withStick.message, 'The PhoenixDVR USB stick is in the box.')
  assert.equal(withStick.olderBox, undefined)
  assert.ok(wroteNothing(shell) && wroteNothing(stick))
  const isUsed = await stopOf(boxWith({...facts, cmdline: USED}))
  assert.match(isUsed.message, /have no memory setting/)
})

test('a boot program that could not be read never counts as one that does not know the setting', async () => {
  const error = await stopOf(boxWith({cmdline: SKIPPED, memconfig: STOCK, cannotRead: true}))
  assert.equal(error.message, 'The installer couldn\'t read how the box started.')
})

test('a start from the PhoenixDVR stick is told as that, not as a box that cannot start Freetvbox', async () => {
  const error = await stopOf(boxWith({cmdline: SKIPPED, memconfig: STOCK, signs: 'PHOENIX_STICK'}))
  assert.equal(error.message, 'The PhoenixDVR USB stick is in the box.')
  assert.match(error.advice, /^Nothing was changed\. Take the stick out/)
})

test('a start that could not be read is never taken for a box that cannot start Freetvbox', async () => {
  const error = await stopOf(boxWith({cmdline: '', memconfig: STOCK}))
  assert.equal(error.message, 'The installer couldn\'t read how the box started.')
  assert.equal(skipsMemorySetting(''), false)
  assert.equal(skipsMemorySetting(undefined), false)
})

test('a box that uses the setting still refuses an uninstall during an install', () => {
  const box = makeBox()
  write(box.root, 'root/freetvbox/pending', '')
  assert.match(box.sh(['request', 'b']).stdout, /REFUSED The install isn't finished/)
  assert.equal(box.sh(['run']).status, 3)
})

test('the clock is set only when the box has none', () => {
  const clockAt = (now) => {
    const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'clock-'))
    fs.writeFileSync(path.join(folder, 'date'),
      `#!/bin/sh\n[ "$1" = +%s ] && { echo ${now}; exit; }\necho "$*" >> ${folder}/set\n`, {mode: 0o755})
    spawnSync('sh', ['-c', setClockCommand({seconds: 1798700000})],
      {env: {...process.env, PATH: `${folder}:${process.env.PATH}`}})
    return fs.existsSync(`${folder}/set`)
  }
  assert.deepEqual([clockAt(120), clockAt(1798600000)], [true, false])
})

const isBoxShell = fs.existsSync('/box/busybox')

test('the date program of the box reads the clock that is sent', {skip: !isBoxShell}, () => {
  const [, sent] = /-s "([^"]+)"/.exec(setClockCommand({seconds: 1798700000}))
  assert.equal(spawnSync('date', ['-u', '-d', sent, '+%s'], {encoding: 'utf8'}).stdout.trim(), '1798700000')
})

const startShellServer = async (tools) => {
  const server = net.createServer((socket) => {
    const shell = spawn('sh', [], {env: {...process.env, PATH: `${tools}:${process.env.PATH}`}})
    let isIn = false
    socket.on('error', () => {})
    shell.stdin.on('error', () => {})
    shell.stdout.on('data', (data) => socket.write(data.toString('latin1').replace(/\n/g, '\r\n')))
    socket.write('(none) login: ')
    socket.on('data', (data) => {
      if (isIn) return shell.stdin.write(data.toString('latin1').replace(/\r\n/g, '\n'))
      isIn = true
      socket.write('# ')
    })
    socket.on('close', () => shell.kill('SIGKILL'))
    sockets.push(socket)
  })
  const sockets = []
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {port: server.address().port, sockets, close: () => {
    sockets.forEach((socket) => socket.destroy())
    return new Promise((resolve) => server.close(resolve))
  }}
}

const pretendTools = (strings) => {
  const tools = fs.mkdtempSync(path.join(os.tmpdir(), 'second-session-'))
  writeTool(tools, 'strings', strings)
  writeTool(tools, 'usleep', 'exec sleep 0.02')
  return tools
}

for (const [name, strings, expected, limitMs] of [
  ['reads the facts', `echo 'MEMCONFIG=${STOCK}'`, `Boot settings, copy 1: MEMCONFIG=${STOCK}`, 20000],
  ['that hangs is given up', 'sleep 6', 'Not read: the box took too long', 1500]]) {
  test(`a real second Telnet session ${name}, while the first one goes on`, async () => {
    const server = await startShellServer(pretendTools(strings))
    try {
      const shell = await openShell({host: '127.0.0.1', port: server.port})
      const reader = readApart({ui: {}, open: () => shell.openAnother(), limitMs, lastWaitMs: limitMs + 1000})
      const startedAt = Date.now()
      assert.equal((await shell.run('echo first')).output, 'first')
      assert.ok(Date.now() - startedAt < 3000)
      const lines = await reader.take()
      assert.ok(lines.includes(expected), lines.join('\n'))
      assert.equal(server.sockets.length, 2)
      assert.equal((await shell.run('echo still here')).output, 'still here')
      shell.close()
    } finally {
      await server.close()
    }
  })
}

const readerOf = (open, more = {}) => {
  const notes = []
  return {notes, reader: readApart({ui: {note: (text) => notes.push(text)}, open: async () => open(), ...more})}
}

test('the facts of the start are read on a session of their own, for the log and the report', async () => {
  let closed = 0
  const {notes, reader} = readerOf(() => ({...boxWith({cmdline: SKIPPED, memconfig: STOCK}), close: () => { closed += 1 }}))
  const lines = await reader.take()
  assert.ok(notes.includes('Before the restart: Memory words of the running start: none'))
  assert.ok(closed > 0)
  const report = await makeFailureReport({shell: null, fingerprint: {}, reason: 'x', beforeRestart: lines})
  assert.ok(report.beforeRestart.some((line) => line.includes('0f7a624290b1969cf09548e21618073d')))
  assert.doesNotMatch(notes.join('\n') + JSON.stringify(report), new RegExp(SERIAL))
})

test('a read that hangs, a session that never opens and one that is refused hold an install for a moment only', async () => {
  const never = () => new Promise(() => {})
  for (const open of [() => ({run: never, close: () => {}}), never, () => { throw new Error('refused') }]) {
    const startedAt = Date.now()
    const {notes, reader} = readerOf(open, {lastWaitMs: 30})
    assert.match((await reader.take())[0], /^Not read: /)
    assert.equal(notes.length, 1)
    assert.ok(Date.now() - startedAt < 1000)
  }
})

const OWN_ENTRY = `? (10.1.2.3) at ${MAC} on en0`
const network = ({table = '', near = [], banner = null} = {}) => ({find: async () => [],
  probe: async ({host}) => banner && host === '10.1.2.3' ? {host, kind: 'service-mode', banner} : null,
  readNeighbours: async () => table, cards: async () => [{id: 'en0', name: 'en0'}],
  macsNear: async () => near})

test('only an answer at an address of the box counts as Service Mode, and a ping as on the network', async () => {
  const seen = async (facts) => whereIsBox({mac: MAC, ...network(facts)})
  const banner = '(none) login:'
  assert.equal(await seen({table: OWN_ENTRY, banner, near: [MAC]}), BACK_IN_SERVICE_MODE)
  assert.equal(await seen({table: OWN_ENTRY, near: [MAC]}), ON_THE_NETWORK)
  assert.equal(await seen({table: OWN_ENTRY, banner: 'freetvbox-0001 login:', near: [MAC]}), ON_THE_NETWORK)
  assert.equal(await seen({table: OWN_ENTRY.replace(MAC, '0c:56:5c:00:00:09'), banner}), null)
  assert.equal(await seen({near: ['0c:56:5c:00:00:09']}), null)
  const isBroken = async () => { throw new Error('x') }
  assert.equal(await whereIsBox({mac: MAC, find: isBroken, cards: isBroken}), null)
})

test('the end of the wait says no more than what was seen, and keeps the advice', async () => {
  const endOf = (place, more) => notBack({mac: MAC, previousHost: 'h', seconds: 360,
    isSilent: async () => false, locate: async () => place, ...more})
  assert.equal((await endOf(BACK_IN_SERVICE_MODE)).message,
    'The box went back to Service Mode, so Freetvbox didn\'t start.')
  const [seen, unseen] = [await endOf(ON_THE_NETWORK), await endOf(null)]
  assert.equal(seen.message, NOT_ANSWERING)
  assert.match(unseen.message, /did not come back within 6 minutes/)
  assert.equal(seen.advice, unseen.advice)
  assert.match((await endOf(ON_THE_NETWORK, {phoenix: {files: true}})).advice, /USB stick/)
})

test('a trial knows Service Mode from the step that failed', async () => {
  const cause = await notBack({mac: MAC, previousHost: 'h', seconds: 360, isSilent: async () => false,
    locate: async () => BACK_IN_SERVICE_MODE})
  const error = new StepError({label: 'Wait for the box to come back on the network', cause})
  const failure = await failTrial({error, ui: {warn: () => {}, info: () => {}}, trialRun: {step: 'x'},
    assessment: {fingerprint: {identity: {factoryVersion: '1.0.2167'}}},
    facts: {mac: MAC, environment: {}, identity: {factoryVersion: '1.0.2167'}}}).catch((caught) => caught)
  assert.match(failure.message, /went back to Service Mode/)
  assert.match(failure.advice, /^The box is in Service Mode now\./)
})

test('a trial that ends in Service Mode does not ask to switch the box off', () => {
  const stopped = trialStopped({reverted: null, factoryVersion: '1.0.2167', cause: 'x', isInServiceMode: true})
  assert.match(stopped.advice, /^The box is in Service Mode now\./)
  assert.doesNotMatch(stopped.advice, /switching the box off/)
})
