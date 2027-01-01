import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {startFetch, showOlderBoxEnd, boxStateOf, factsCommand, parseFacts, originalOf}
  from '../src/failed-drive.js'
import {returnStateCommand} from '../src/fetch-return.js'
import {TelnetError} from '../src/telnet.js'

const MAC = '0c:56:5c:00:00:01'
const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const INSTALLED = `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`
const KNOWN = {mac: MAC, rootPassword: 'secret', fallbackAddress: '169.254.1.1',
  originalMemconfig: STOCK}
const DEAD_DRIVE = {mac: MAC, uptime: 90, hooked: 1, mounted: 0, running: 0, retrying: 1,
  staysOn: 0, reachedData: 0, uninstalling: 0, uninstallFailures: '', diskReboots: 1,
  original: STOCK}

const fakeBox = ({facts = {}, copies, flush = 'FLUSH_DONE', failedWrites = 0, dropAt,
  state = 'service-mode', signs = '', model = 'M616T', tuners = 4,
  cmdline = `HYBROAD_7252 rw runlevel=4 ${STOCK} HYBROAD_SECURE_BOOT`} = {}) => {
  const box = {
    log: [], writes: [], signs,
    facts: {...DEAD_DRIVE, ...facts},
    copies: copies || [1, 2].map(() => ({MEMCONFIG: INSTALLED, RUNLEVEL: '4', TAG: 'a'})),
    closed: 0,
  }
  let failuresLeft = failedWrites
  const run = async (command) => {
    box.log.push(command)
    if (command.startsWith('echo mac=')) {
      return {code: 0, output: Object.entries(box.facts).map(([k, v]) => `${k}=${v}`).join('\n')}
    }
    if (command.startsWith('dd if=/dev/mmcblk0p3')) {
      return {code: 0, output: [model, 'brcm,bcm7439b0', '0000000 162 122 000 000', 'v1.29',
        'Version 1.0.2077'].join('\n@@\n')}
    }
    if (command.startsWith('while read -r device')) return {code: 0, output: box.signs}
    if (command === returnStateCommand()) return {code: 0, output: `${state}\noriginal=\ncomplete`}
    if (command.startsWith('cat /sys/class/net/eth0/address')) {
      return {code: 0, output: [box.facts.mac, 'Version 1.0.2077', cmdline, String(tuners), '', '1',
        'absent', 'current', 'current', '10.1.2.3/8'].join('\n@@\n')}
    }
    const partition = /^strings \/dev\/mmcblk0p(\d)/.exec(command)
    if (partition) {
      return {code: 0, output: Object.entries(box.copies[partition[1] - 1])
        .map(([k, v]) => `${k}=${v}`).join('\n')}
    }
    const write = /yuxing-utility\.elf -env (\w+) '([^']*)'/.exec(command)
    if (write) {
      if (dropAt === write[1]) throw new TelnetError('The box closed the telnet session.', 'closed')
      if (failuresLeft-- > 0) return {code: 0, output: 'write failed'}
      box.writes.push(write.slice(1, 3))
      for (const copy of box.copies) copy[write[1]] = write[2]
      return {code: 0, output: 'congratulation, ok'}
    }
    if (command.startsWith('sync & flush')) return {code: 0, output: flush}
    return {code: 0, output: ''}
  }
  box.shell = {run, close: () => { box.closed++ }}
  return box
}

const quietUi = ({confirm = true, onConfirm = () => {}} = {}) => ({
  step: async (label, action) => action(),
  confirm: async () => { onConfirm(); return confirm },
  title: () => {}, table: () => {}, line: () => {}, info: () => {},
})

const run = (box, {options, ui = quietUi(), host, boxes = [KNOWN], open, timing} = {}) =>
  startFetch({host, ui, options, open: open || (async () => box.shell),
    readBoxes: async () => boxes,
    readState: async (mac) => boxes.find((state) => state.mac === mac) || null,
    timing: {pauseMs: 0, connectSeconds: 0.05, waitSeconds: 0.05, ...timing}})

const changedNothing = (box) => {
  assert.deepEqual(box.writes, [])
  assert.ok(!box.log.some((command) => /reboot;|disk-reboots\.new/.test(command)))
}

test('a dead drive gets MEMCONFIG first, then RUNLEVEL 1, then the restart', async () => {
  const box = fakeBox()
  assert.deepEqual(await run(box), {mac: MAC, serviceMode: false})
  assert.deepEqual(box.writes, [['MEMCONFIG', STOCK], ['RUNLEVEL', '1']])
  assert.match(box.log.at(-1), /^setsid sh -c "sleep 2; reboot; sleep 60; reboot -n -f"/)
  assert.ok(!box.log.some((command) => /\brm\b/.test(command)))
  assert.equal(box.closed, 1)
})

test('the box stops its own disk restarts before the first boot setting changes', async () => {
  const box = fakeBox()
  await run(box)
  const hold = box.log.findIndex((command) => command.startsWith('echo 3 > /root/freetvbox/disk-reboots.new'))
  const write = box.log.findIndex((command) => command.includes('-env MEMCONFIG'))
  assert.ok(hold >= 0 && hold < write)
})

test('--service-mode leaves RUNLEVEL 4 as it is', async () => {
  const box = fakeBox()
  assert.deepEqual(await run(box, {options: {serviceMode: true}}), {mac: MAC, serviceMode: true})
  assert.deepEqual(box.writes, [['MEMCONFIG', STOCK]])
})

test('--dry-run and a "no" change nothing', async () => {
  const dry = fakeBox()
  assert.deepEqual(await run(dry, {options: {dryRun: true}}), {dryRun: true})
  changedNothing(dry)
  const refused = fakeBox()
  assert.deepEqual(await run(refused, {ui: quietUi({confirm: false})}), {cancelled: true})
  changedNothing(refused)
})

test('a working drive and a running uninstall are refused', async () => {
  for (const facts of [{mounted: 1}, {running: 1}]) {
    const box = fakeBox({facts})
    await assert.rejects(run(box), /hard drive in this box works/)
    changedNothing(box)
  }
  const box = fakeBox({facts: {uninstalling: 1, uninstallFailures: 1}})
  await assert.rejects(run(box), /An uninstall is running/)
  changedNothing(box)
})

test('settings that do not match the saved original are refused', async () => {
  const other = STOCK.replace('380m', '400m')
  const cases = [
    {facts: {original: other}},
    {facts: {original: ''}, boxes: [{...KNOWN, originalMemconfig: undefined}]},
    {copies: [{MEMCONFIG: other, RUNLEVEL: '4'}, {MEMCONFIG: INSTALLED, RUNLEVEL: '4'}]},
    {copies: [{MEMCONFIG: INSTALLED, RUNLEVEL: '4', TAG: 'a'}, {MEMCONFIG: INSTALLED, RUNLEVEL: '4', TAG: 'b'}]},
    {copies: [{MEMCONFIG: INSTALLED, RUNLEVEL: '4'}, {}]},
  ]
  for (const {boxes, ...setup} of cases) {
    const box = fakeBox(setup)
    await assert.rejects(run(box, {boxes}), (error) => /^Nothing was changed\./.test(error.advice))
    changedNothing(box)
  }
})

test('one saved copy of the original is enough', () => {
  const copies = [{MEMCONFIG: INSTALLED}, {MEMCONFIG: INSTALLED}]
  assert.equal(originalOf({copies, onBox: '', onComputer: STOCK}), STOCK)
  assert.equal(originalOf({copies, onBox: STOCK, onComputer: undefined}), STOCK)
  assert.equal(originalOf({copies, onBox: STOCK.slice(0, 9), onComputer: STOCK}), STOCK)
  assert.throws(() => originalOf({copies, onBox: INSTALLED, onComputer: undefined}), /No saved copy/)
})

test('a run after a stop between the two writes finishes in Service Mode', async () => {
  const box = fakeBox({facts: {hooked: 0, retrying: 1, uptime: 20},
    copies: [1, 2].map(() => ({MEMCONFIG: STOCK, RUNLEVEL: '4'}))})
  await run(box, {host: '10.1.2.3'})
  assert.deepEqual(box.writes, [['RUNLEVEL', '1']])
  assert.ok(!box.log.some((command) => command.includes('disk-reboots.new')))
})

test('a stop inside a write leaves one copy changed, and the next run repairs it', async () => {
  const box = fakeBox({copies: [{MEMCONFIG: STOCK, RUNLEVEL: '4'}, {MEMCONFIG: INSTALLED, RUNLEVEL: '4'}]})
  await run(box)
  assert.deepEqual(box.copies, [1, 2].map(() => ({MEMCONFIG: STOCK, RUNLEVEL: '1'})))
})

test('a finished change writes nothing the second time', async () => {
  const box = fakeBox({copies: [1, 2].map(() => ({MEMCONFIG: STOCK, RUNLEVEL: '1'}))})
  await run(box)
  assert.deepEqual(box.writes, [])
})

test('a write that is not confirmed is tried again, and never restarts the box', async () => {
  const once = fakeBox({failedWrites: 1})
  await run(once)
  assert.deepEqual(once.writes, [['MEMCONFIG', STOCK], ['RUNLEVEL', '1']])
  const never = fakeBox({failedWrites: 99})
  await assert.rejects(run(never), (error) => /not confirmed/.test(error.message) &&
    !/Nothing was changed/.test(error.advice))
  assert.ok(!never.log.some((command) => command.includes('reboot;')))
  const dropped = fakeBox({dropAt: 'RUNLEVEL'})
  await assert.rejects(run(dropped), /not confirmed/)
  assert.deepEqual(dropped.writes, [['MEMCONFIG', STOCK]])
  assert.ok(!dropped.log.some((command) => command.includes('reboot;')))
})

test('a drive that blocks sync stops the change before the first write', async () => {
  const box = fakeBox({flush: 'FLUSH_BUSY'})
  await assert.rejects(run(box), /still blocks the box/)
  changedNothing(box)
})

test('a drive that comes back while the question waits stops the change', async () => {
  const box = fakeBox()
  const ui = quietUi({onConfirm: () => { box.facts.mounted = 1 }})
  await assert.rejects(run(box, {ui}), (error) => /works at the moment/.test(error.message) &&
    /Switch the box off at the wall/.test(error.advice))
  changedNothing(box)
})

test('a stop after the restart hold puts the old restart count back', async () => {
  const holdCommands = (box) => box.log.filter((command) => command.includes('disk-reboots.new'))
    .map((command) => command.split(' ')[1])
  const cases = [
    [(box) => { box.facts.mounted = 1 }, /works at the moment/],
    [(box) => { box.facts.uninstalling = 1 }, /state of the box changed/],
    [() => { throw new TelnetError('gone', 'closed') }, /gone/],
    [() => ({code: 1, output: ''}), /not writable/],
  ]
  for (const [atHold, message] of cases) {
    const box = fakeBox()
    const plainRun = box.shell.run
    box.shell.run = async (command) => {
      const answer = await plainRun(command)
      return command.startsWith('echo 3 > ') ? atHold(box) || answer : answer
    }
    await assert.rejects(run(box), (error) => message.test(error.message) &&
      /^Nothing was changed\./.test(error.advice))
    assert.deepEqual(holdCommands(box), ['3', '1'])
    assert.deepEqual(box.writes, [])
    assert.ok(!box.log.some((command) => command.includes('reboot;')))
  }
})

test('the command waits through a restart and a closed session', async () => {
  const box = fakeBox({facts: {uptime: 600}})
  let opened = 0
  const open = async () => {
    opened++
    if (opened === 2) throw new TelnetError('no route', 'connect')
    if (opened === 3) box.facts.uptime = 70
    return box.shell
  }
  const plainRun = box.shell.run
  let reads = 0
  box.shell.run = async (command) => {
    if (command.startsWith('echo mac=') && ++reads === 2) throw new TelnetError('gone', 'closed')
    return plainRun(command)
  }
  await run(box, {open, timing: {waitSeconds: 5}})
  assert.equal(opened, 3)
  assert.equal(box.writes.length, 2)
})

test('no reply and a refused login each say what to do', async () => {
  const box = fakeBox()
  const fails = (code) => async () => { throw new TelnetError(code, code) }
  await assert.rejects(run(box, {open: fails('connect')}), (error) =>
    /No reply/.test(error.message) && /network cable/.test(error.advice))
  await assert.rejects(run(box, {open: fails('auth')}), /did not accept the logins/)
  await assert.rejects(run(box, {boxes: []}), (error) => /no saved login/.test(error.message) &&
    error.advice === 'Nothing was changed. If the box is in Service Mode, add the address from the ' +
      'top right of the TV: freetvbox start-fetch <address>. If Freetvbox was on the box, use the ' +
      'computer that installed it.')
})

test('without an address, the fallback address and the password of that box are used', async () => {
  const box = fakeBox()
  const seen = []
  await run(box, {boxes: [{...KNOWN, fallbackAddress: undefined}],
    open: async (access) => { seen.push(access); return box.shell }})
  assert.deepEqual(seen.map(({host}) => host), ['169.254.1.1'])
  const end = KNOWN.mac.replace(/:/g, '').slice(-4)
  assert.equal(await seen[0].passwordFor(`freetvbox-${end} login: `), 'secret')
  assert.equal(await seen[0].passwordFor('freetvbox-ffff login: '), null)
})

test('boxStateOf waits near a restart and early in a start', () => {
  const state = (facts) => boxStateOf(parseFacts(Object.entries({...DEAD_DRIVE, ...facts})
    .map(([k, v]) => `${k}=${v}`).join('\n')))
  assert.equal(state({}), 'ready')
  assert.equal(state({uptime: 6}), 'starting')
  assert.equal(state({uptime: 481}), 'restarting-soon')
  assert.equal(state({uptime: 481, diskReboots: 3}), 'ready')
  assert.equal(state({uptime: 9000, diskReboots: 3, staysOn: 1}), 'ready')
  assert.equal(state({retrying: 0}), 'starting')
  assert.equal(state({retrying: 0, uptime: 120}), 'ready')
  assert.equal(state({retrying: 0, uptime: 120, reachedData: 1}), 'starting')
  assert.equal(state({uninstalling: 1, uninstallFailures: 3}), 'ready')
})

test('an answer that is cut short is not taken as a state', () => {
  assert.throws(() => parseFacts('mac=x\nuptime=90\nhooked=1'), /could not be read/)
  assert.throws(() => parseFacts(''), /could not be read/)
})

test('the state command reads a real folder tree', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), `failed-drive-${process.pid}-`))
  const put = (name, text) => {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text)
  }
  const read = () => parseFacts(spawnSync('sh', ['-c', factsCommand({root})], {encoding: 'utf8'}).stdout)
  put('sys/class/net/eth0/address', `${MAC}\n`)
  put('proc/uptime', '700.12 300.00\n')
  put('proc/cmdline', `HYBROAD_7252 rw runlevel=4 ${INSTALLED}\n`)
  put('proc/mounts', '/dev/mmcblk0p11 /root ext4 rw 0 0\n')
  put('root/freetvbox/memconfig.original', STOCK)
  put('root/freetvbox/disk-reboots', '3\n')
  put('root/freetvbox/boot.log', 'STAGE drivers uptime=5.19\n' +
    'DISK mount failed; retrying every 30s for 600s\nDISK_SCREEN shown uptime=6.1\n' +
    'STOP: mount failed; 3 reboots done, disk screen stays\n')
  assert.deepEqual(read(), {mac: MAC, uptime: 700, hooked: true, mounted: false, running: false,
    retrying: true, staysOn: true, reachedData: false, uninstalling: false, uninstallFailures: 0,
    diskReboots: 3, original: STOCK})
  put('proc/mounts', '/dev/sda1 /tmp/sda1 xfs rw 0 0\n')
  put('proc/cmdline', `rw runlevel=4 ${STOCK}\n`)
  put('root/freetvbox/uninstall/requested', 'b 1\n')
  put('root/freetvbox/uninstall/failures', '2\n')
  fs.rmSync(path.join(root, 'root/freetvbox/boot.log'))
  const later = read()
  assert.deepEqual([later.mounted, later.hooked, later.uninstalling, later.uninstallFailures,
    later.retrying], [true, false, true, 2, false])
  fs.rmSync(root, {recursive: true, force: true})
})

test('the lines that the state command reads are the ones boot.sh prints', () => {
  const script = fs.readFileSync(new URL('../../boot-hook/boot.sh', import.meta.url), 'utf8')
  assert.match(script, /echo "DISK \$1; retrying every /)
  assert.match(script, /disk screen stays"/)
  assert.match(script, /stage data$/m)
  assert.match(script, /disk_reboot_limit=3/)
  assert.match(script, /disk_retry_seconds=600/)
})

test('the fourth start of boot.sh is read as ready, before and behind the disk screen', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), `fourth-start-${process.pid}-`))
  const home = path.join(root, 'root/freetvbox')
  fs.mkdirSync(home, {recursive: true})
  for (const folder of ['sys/class/net/eth0', 'proc']) {
    fs.mkdirSync(path.join(root, folder), {recursive: true})
  }
  fs.writeFileSync(path.join(root, 'sys/class/net/eth0/address'), `${MAC}\n`)
  fs.writeFileSync(path.join(root, 'proc/uptime'), '70.12 60.00\n')
  fs.writeFileSync(path.join(root, 'proc/cmdline'), `rw runlevel=4 ${INSTALLED}\n`)
  fs.writeFileSync(path.join(root, 'proc/mounts'), '')
  fs.writeFileSync(path.join(home, 'disk-reboots'), '3\n')
  const bootLog = path.join(home, 'boot.log')
  const quietWaitLog = path.join(root, 'quiet-wait.log')
  const script = fs.readFileSync(new URL('../../boot-hook/boot.sh', import.meta.url), 'utf8')
    .replace(/^home=.*$/m, `home='${home}'`)
    .replace(/\nmain\n$/, `
sleep() { [ -f '${quietWaitLog}' ] || cp '${bootLog}' '${quietWaitLog}'; }
sata_present() { return 1; }
show_disk_screen() { disk_screen_shown=1; echo "DISK_SCREEN shown uptime=200"; }
retry_disk "/dev/sda1 missing" > '${bootLog}'
`)
  assert.equal(spawnSync('sh', ['-c', script], {encoding: 'utf8'}).status, 3)
  const read = () => parseFacts(spawnSync('sh', ['-c', factsCommand({root})], {encoding: 'utf8'}).stdout)
  const stopped = read()
  assert.equal(boxStateOf(stopped), 'ready')
  assert.equal(stopped.staysOn, true)
  const quietLog = fs.readFileSync(quietWaitLog, 'utf8')
  assert.doesNotMatch(quietLog, /DISK_SCREEN/)
  fs.writeFileSync(bootLog, quietLog)
  const waiting = read()
  assert.equal(boxStateOf(waiting), 'ready')
  assert.deepEqual([waiting.retrying, waiting.staysOn], [true, false])
  fs.rmSync(root, {recursive: true, force: true})
})

const OLDER = {facts: {hooked: 0, mounted: 1, retrying: 0, diskReboots: '', original: ''}, boxes: []}
const olderBox = (setup = {}) => fakeBox({...OLDER, ...setup,
  copies: setup.copies ?? [1, 2].map(() => ({RUNLEVEL: '4', BOLT_VERSION: '1.05.915'}))})
const runOlder = (box, details) => run(box, {host: '10.1.2.3', boxes: [], ...details})
const restartsOf = ({log}) => log.filter((command) => command.includes('sleep 2; reboot')).length

test('a box with no memory setting gets one setting and a restart, and a second run only restarts', async () => {
  const box = olderBox()
  for (const times of [1, 2]) {
    assert.deepEqual(await runOlder(box), {mac: MAC, serviceMode: false, isOlderBox: true})
    assert.deepEqual([box.writes, restartsOf(box), box.closed], [[['RUNLEVEL', '1']], times, times])
    assert.ok(box.copies.every((copy) => !('MEMCONFIG' in copy)))
  }
})

test('--dry-run and a "no" change nothing on a box with no memory setting, twice', async () => {
  const box = olderBox()
  for (const _ of [1, 2]) {
    assert.deepEqual(await runOlder(box, {options: {dryRun: true}}), {dryRun: true})
    assert.deepEqual(await runOlder(box, {ui: quietUi({confirm: false})}), {cancelled: true})
  }
  changedNothing(box)
  assert.equal(restartsOf(box), 0)
})

test('a box with no memory setting that is not safe to change is refused', async () => {
  const BOLT = {BOLT_VERSION: '1.05.915'}
  const cases = [
    {copies: [{RUNLEVEL: '4', ...BOLT}, {RUNLEVEL: '1', KERNEL: '2', ...BOLT}]},
    {copies: [{RUNLEVEL: '4', ...BOLT}, {RUNLEVEL: '4', MEMCONFIG: STOCK, ...BOLT}]},
    {copies: [1, 2].map(() => ({RUNLEVEL: '4', MEMCONFIG: '', ...BOLT}))},
    {state: 'service-mode\nours'}, {state: 'service-mode\nrunning'}, {state: ''},
    {facts: {...OLDER.facts, original: STOCK}},
  ]
  for (const setup of cases) {
    const box = olderBox(setup)
    for (const _ of [1, 2]) {
      await assert.rejects(runOlder(box), ({advice}) => /^Nothing was changed\./.test(advice))
    }
    changedNothing(box)
    assert.equal(restartsOf(box), 0)
  }
})

test('a box with no memory setting that is not a Fetch Mighty is refused before the plan', async () => {
  for (const setup of [{model: 'X100T'}, {tuners: 2}, {model: ''}]) {
    const box = olderBox(setup)
    let questions = 0
    const ui = {...quietUi({onConfirm: () => { questions += 1 }}), title: () => { questions += 1 }}
    for (const options of [{}, {dryRun: true}]) {
      await assert.rejects(runOlder(box, {ui, options}), ({message, advice}) =>
        /cannot use this box/.test(message) && /Nothing was changed\./.test(advice))
    }
    changedNothing(box)
    assert.deepEqual([questions, restartsOf(box)], [0, 0])
  }
})

test('a write that stopped between the two copies is finished by the next run', async () => {
  const box = olderBox({copies: ['1', '4'].map((RUNLEVEL) => ({RUNLEVEL, BOLT_VERSION: '1.05.915'}))})
  assert.equal((await runOlder(box)).isOlderBox, true)
  assert.deepEqual([box.writes, restartsOf(box)], [[['RUNLEVEL', '1']], 1])
})

test('a box that got a memory setting on the way back is left on, twice', async () => {
  const box = olderBox({copies: [1, 2].map(() => ({RUNLEVEL: '1', MEMCONFIG: STOCK}))})
  for (const _ of [1, 2]) {
    await assert.rejects(runOlder(box), ({advice}) => /^Leave the box on\. Don't switch it off/.test(advice))
  }
  changedNothing(box)
})

test('the plan warns that an update can close Service Mode before the question', async () => {
  const lines = []
  const add = (text) => lines.push(text)
  await runOlder(olderBox(), {ui: {...quietUi({confirm: false, onConfirm: () => add('QUESTION')}), info: add}})
  const at = lines.findIndex((line) => /may close Service\sMode/.test(line))
  assert.ok(at >= 0 && at < lines.indexOf('QUESTION'))
})

test('a saved setting on this computer closes the way only for a box that started with its memory words', async () => {
  const lines = []
  const ui = {...quietUi(), info: (text) => lines.push(text)}
  const box = olderBox({cmdline: 'HYBROAD_7252 rw runlevel=4 HYBROAD_SECURE_BOOT'})
  assert.equal((await runOlder(box, {ui, boxes: [KNOWN]})).isOlderBox, true)
  assert.deepEqual([box.writes, restartsOf(box)], [[['RUNLEVEL', '1']], 1])
  assert.ok(lines.includes('This box started without a memory setting that Freetvbox needs (MEMCONFIG).'))
  assert.doesNotMatch(lines.join(' '), /older boxes|PhoenixDVR/)
  for (const [cmdline, next] of [[undefined, /^Nothing was changed\. Run "freetvbox install <address>"\. It puts the setting back\./],
    ['', /^Nothing was changed\. Start a discussion/]]) {
    const refused = olderBox({cmdline})
    await assert.rejects(runOlder(refused, {boxes: [KNOWN]}), ({advice}) => next.test(advice))
    changedNothing(refused)
    assert.equal(restartsOf(refused), 0)
  }
})

test('the plan in the terminal says until when the TV shows Service Mode', async () => {
  const lines = []
  await runOlder(olderBox(), {ui: {...quietUi({confirm: false}), info: (text) => lines.push(text)}})
  assert.ok(lines.includes('Until you go back to Fetch, the TV shows only the Service\u00a0Mode screen.'))
  assert.doesNotMatch(lines.join(' '), /Until you do/)
})

test('the plan for a box from PhoenixDVR names the stick, not an older box', async () => {
  const lines = []
  const copies = [1, 2].map(() => ({RUNLEVEL: '4', BOLT_VERSION: '1.05.915', STARTUP: 'usbdisk0:phoenix/start'}))
  await runOlder(olderBox({copies}), {ui: {...quietUi({confirm: false}), info: (text) => lines.push(text)}})
  assert.ok(lines.includes('This box started without a memory setting that Freetvbox needs (MEMCONFIG).'))
  assert.ok(lines.includes('Leave the PhoenixDVR USB stick out of the box.'))
  assert.doesNotMatch(lines.join(' '), /older boxes|click/)
})

test('a PhoenixDVR stick in the box stops the way back before the plan, also with a dead drive', async () => {
  const PHOENIX = {copies: [1, 2].map(() => ({RUNLEVEL: '4', BOLT_VERSION: '1.05.915', STARTUP: 'usbdisk0:phoenix/start'}))}
  for (const [box, run_, next] of [[olderBox({...PHOENIX, signs: 'PHOENIX_STICK'}), runOlder, /switch the box off and on/],
    [fakeBox({signs: 'PHOENIX_STICK'}), run, /then run the command again/]]) {
    const shown = []
    const ui = {...quietUi({onConfirm: () => shown.push('QUESTION')}), title: (text) => shown.push(text)}
    for (const options of [{}, {dryRun: true}]) {
      await assert.rejects(run_(box, {ui, options}), ({message, advice}) =>
        message === 'The PhoenixDVR USB stick is in the box.' && /^Nothing was changed\. Take the stick out/.test(advice) &&
        next.test(advice))
    }
    changedNothing(box)
    assert.deepEqual([shown, restartsOf(box)], [[], 0])
    box.signs = ''
    await run_(box)
    assert.equal(box.writes.at(-1).join('='), 'RUNLEVEL=1')
  }
})

test('a stick that goes in while the question waits stops the change too', async () => {
  const box = olderBox()
  await assert.rejects(runOlder(box, {ui: quietUi({onConfirm: () => { box.signs = 'PHOENIX_STICK' }})}),
    ({message}) => /PhoenixDVR USB stick is in the box/.test(message))
  changedNothing(box)
  assert.equal(restartsOf(box), 0)
})

test('a saved original on the box or --service-mode keeps the usual refusal', async () => {
  for (const {facts, ...details} of [{facts: {original: STOCK}}, {options: {serviceMode: true}}]) {
    const box = olderBox()
    Object.assign(box.facts, facts)
    await assert.rejects(runOlder(box, details), ({advice}) => /^Nothing was changed\./.test(advice))
    changedNothing(box)
  }
})

test('a write that does not stick, or a closed connection, never restarts a box with no memory setting', async () => {
  for (const setup of [{failedWrites: 99}, {dropAt: 'RUNLEVEL'}]) {
    const box = olderBox(setup)
    for (const _ of [1, 2]) {
      await assert.rejects(runOlder(box), ({advice}) => /^Switch the box off and on at the wall\./.test(advice))
    }
    assert.deepEqual([box.writes, restartsOf(box), box.closed], [[], 0, 2])
  }
})

test('the end says what to do when the TV still shows Service Mode, with no word about an update', () => {
  const lines = []
  showOlderBoxEnd({ui: {info: (text) => lines.push(text)}})
  assert.match(lines.at(-1), /off and on at the wall/)
  assert.doesNotMatch(lines.join(' '), /update/)
})
