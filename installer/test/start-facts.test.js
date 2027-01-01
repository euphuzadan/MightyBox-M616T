import {describe, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {hasCommand, runShell, write, writeTool} from './uninstall-fixtures.js'
import {makeFailureReport} from '../src/failure-report.js'
import {readLibraryFacts, withLibraryFacts} from '../src/library-facts.js'
import {inCodeBlock, reportText} from '../src/report-text.js'
import {COPY_LIMIT, createRunLog} from '../src/run-log.js'
import {doctor} from '../src/manage.js'
import {limited, readStartFacts, startFactsCommands} from '../src/start-facts.js'

const SERIAL = '709070001234'
const MAC = '0c:56:5c:12:34:56'
const START = 'HYBROAD_7252 rw runlevel=4 vmalloc=380m bmem=768m@1279m bmem=970m@2099m HYBROAD_SECURE_BOOT'
const KERNEL_LOG = ['[    0.000000] Booting Linux on physical CPU 0x0',
  '[    0.000000] cma: Reserved 1416 MiB at 0x0000000027400000',
  `[    0.000000] Kernel command line: ${START} serial=${SERIAL} bmem=1m`,
  '[    0.000000] Memory: 566824K/3145728K available (6532K kernel code, 2510848K cma-reserved, 5560K highmem)',
  '[    0.000000]     vmalloc : 0xe7800000 - 0xff000000   ( 376 MB)',
  '[    0.000000]     lowmem  : 0xc0000000 - 0xe7400000   ( 628 MB)',
  `[    3.100000] eth0: mac address ${MAC}`,
  '[    1.012354] brcm-cma brcm-cma.1: Added CMA device @ PA=0x80000000 LEN=0x3fc00000',
  `[    9.000000] usb: SerialNumber: ${SERIAL}`]
const PROGRAM = [`BOARDSN=${SERIAL}`, 'STARTUP', 'usbdisk0', 'Automatic startup canceled',
  'boot flash0.kernel1', "boot flash0.factorytest 'HYBROAD_7252 rw runlevel=4 HYBROAD_SECURE_BOOT'"]
const USUAL_FILES = {
  'dev/mmcblk0boot0': PROGRAM.join('\0'),
  'proc/meminfo': 'MemTotal:        3075112 kB\nMemFree:          100000 kB\nCached: 5 kB\n' +
    'VmallocTotal:     385024 kB\nCmaTotal: 2510848 kB\n',
  'proc/bcmdriver/meminfo': `heap 0 size 0x58800000\nserial ${SERIAL} ${MAC}\n`,
  'proc/device-tree/chosen/bootargs': `${START} boardsn=${SERIAL}\0`,
  'proc/device-tree/memory/reg': Buffer.from([0, 0, 0, 0, 0x40, 0, 0, 0]),
  'home/hybroad/local.rc': `#!/bin/sh\nmount /root\nwifi psk=hunter2 /root\ncase $runlevel in\n./eWindow\n`,
  'etc/inittab': '::sysinit:/etc/init.d/rcS\n',
}

const pretendBox = ({files = {}, log = KERNEL_LOG} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'start-facts-'))
  const all = {...USUAL_FILES, ...files}
  Object.entries(all).filter(([, text]) => text !== null).forEach(([name, text]) => write(root, name, text))
  fs.mkdirSync(path.join(root, 'etc/init.d'), {recursive: true})
  fs.mkdirSync(path.join(root, 'tools'))
  write(root, 'dmesg.txt', log.length ? `${log.join('\n')}\n` : '')
  writeTool(path.join(root, 'tools'), 'dmesg', `cat '${root}/dmesg.txt'`)
  writeTool(path.join(root, 'tools'), 'usleep', 'exec sleep 0.02')
  writeTool(path.join(root, 'tools'), 'uname', 'echo "3.14.28-1.6 #5 SMP Thu May 18 10:34:29 CST 2017"')
  if (!hasCommand('md5sum')) writeTool(path.join(root, 'tools'), 'md5sum', 'echo "$(md5 -q)  -"')
  const env = {...process.env, PATH: `${root}/tools:${process.env.PATH}`}
  return {run: async (command) => {
    const local = command.replace(/(?<![\w/])\/(dev\/mmcblk0boot0|proc|home\/hybroad|etc)(?=[/ ;]|$)/g, `${root}/$1`)
    const {status, stdout} = await runShell({command: local, env})
    return {code: status, output: stdout.replaceAll(root, '')}
  }}
}

const has = (lines, text) => assert.ok(lines.includes(text), `${text}\n--- in ---\n${lines.join('\n')}`)

describe('the facts of a start', {concurrency: 4}, () => {
test('the facts of a start hold the boot program, memory, kernel and start scripts', async () => {
  const lines = await readStartFacts(pretendBox())
  for (const line of ['STARTUP in the boot program: found (1 line)', 'Other text in the boot program: usbdisk0',
    'Other text in the boot program: boot flash0.kernel1',
    'Memory: MemTotal: 3075112 kB, MemFree: 100000 kB, VmallocTotal: 385024 kB, CmaTotal: 2510848 kB',
    'Memory of the driver: heap 0 size 0x58800000',
    'Memory words in the device tree: vmalloc=380m bmem=768m@1279m bmem=970m@2099m',
    'Start words in the device tree: HYBROAD_7252 runlevel=4 HYBROAD_SECURE_BOOT',
    'Memory layout in the device tree: 0000000040000000',
    'Kernel: 3.14.28-1.6 #5 SMP Thu May 18 10:34:29 CST 2017',
    'Kernel log: cma: Reserved 1416 MiB at 0x0000000027400000',
    'Kernel log: vmalloc : 0xe7800000 - 0xff000000   ( 376 MB)',
    'Kernel log: brcm-cma brcm-cma.1: Added CMA device @ PA=0x80000000 LEN=0x3fc00000',
    'Start script /home/hybroad/local.rc, line 4:case $runlevel in',
    'Start script /etc/init.d/rcS: not on this box']) has(lines, line)
  assert.match(lines.join('\n'), /Start script \/etc\/inittab: checksum [0-9a-f]{32}, 0 lines of interest/)
})

test('no serial number, address or password is in the facts', async () => {
  const text = (await readStartFacts(pretendBox())).join('\n')
  assert.doesNotMatch(text, new RegExp(`${SERIAL}|${MAC}|hunter2|ommand line`, 'i'))
})

test('a boot program without the word is told apart from one that was not read', async () => {
  const without = await readStartFacts(pretendBox({files: {'dev/mmcblk0boot0': 'first text\0second text'}}))
  has(without, 'STARTUP in the boot program: not found in 2 lines of text')
  for (const text of [null, '']) {
    has(await readStartFacts(pretendBox({files: {'dev/mmcblk0boot0': text}})),
      'STARTUP in the boot program: could not be read')
  }
})

test('files that are missing are said to be unread, and the start of an old kernel log is said to be gone', async () => {
  const none = Object.fromEntries(Object.keys(USUAL_FILES).map((name) => [name, null]))
  const lines = await readStartFacts(pretendBox({files: none, log: ['[ 99.0] something else']}))
  for (const name of ['Memory', 'Memory of the driver', 'Memory words in the device tree',
    'Start words in the device tree', 'Memory layout in the device tree']) has(lines, `${name}: could not be read`)
  has(lines, 'Kernel log: the first lines of the start are gone')
  has(await readStartFacts(pretendBox({log: []})), 'Kernel log: could not be read')
  has(await readStartFacts(pretendBox({log: KERNEL_LOG.slice(0, 1)})), 'Kernel log: no memory lines at the start')
})

test('an answer that is cut off never says that something is not there', async () => {
  const whole = pretendBox({files: {'dev/mmcblk0boot0': 'first text\0second text'}})
  for (const share of [0, 0.2, 0.5, 0.8, 0.95]) {
    const lines = await readStartFacts({run: async (command) => {
      const {output} = await whole.run(command)
      return {code: 0, output: output.slice(0, Math.floor(output.length * share))}
    }})
    assert.doesNotMatch(lines.join('\n'), /not found|no memory lines|are gone/, `${share}`)
  }
})

test('a serial number is masked next to letters too, and addresses stay readable', async () => {
  const texts = [`SN${SERIAL}`, `unit x${SERIAL}`, `${SERIAL}AB`, `FACE${SERIAL}`, `id_${SERIAL}_a`]
  const driver = ['heap at 0x0000000027400000', 'heap at 0x00000000A7400000 size 58800000', ...texts].join('\n')
  const text = (await readStartFacts(pretendBox({files: {'proc/bcmdriver/meminfo': `${driver}\n`}}))).join('\n')
  assert.doesNotMatch(text, new RegExp(SERIAL))
  assert.match(text, /SN\*{8}/)
  assert.match(text, /heap at 0x0000000027400000/)
  assert.match(text, /heap at 0x00000000A7400000 size 58800000/)
})

test('a read that takes too long names every part that is missing, and nothing more is asked', async () => {
  let count = 0
  const lines = await readStartFacts({run: async (_command, {timeoutMs}) => {
    count += 1
    assert.ok(timeoutMs <= 30000)
    throw new Error('Timed out')
  }})
  assert.equal(count, 1)
  assert.deepEqual(lines, ['STARTUP in the boot program', 'Memory', 'Kernel', 'Start scripts']
    .map((name) => `${name}: could not be read (Timed out)`))
})

test('a read that hangs is given up on the box, and its late text never falls into the next read', async () => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'late-text-'))
  const waitFor = (name) => `while [ ! -e ${folder}/${name} ]; do sleep 0.1; done`
  const hung = `{ echo first; ${waitFor('next')}; echo late; : > ${folder}/said; }`
  const next = `{ : > ${folder}/next; ${waitFor('said')}; echo own; }`
  const {output} = await pretendBox().run([limited({command: hung, mark: 'one', seconds: 3}),
    limited({command: next, mark: 'two', seconds: 60})].join('; '))
  assert.deepEqual(output.trim().split('\n').sort(), ['one first', 'one late', 'two own'])
})

test('lines without the mark of the read are dropped', async () => {
  const box = pretendBox()
  const lines = await readStartFacts({run: async (command) => {
    const {output} = await box.run(command)
    return {code: 0, output: `Rffffffff @@startup\nRffffffff 77\n@@startup\n88\n${output}`}
  }})
  has(lines, 'STARTUP in the boot program: found (1 line)')
  assert.doesNotMatch(lines.join('\n'), /found \((77|88)/)
})

test('long parts are cut, and the count of the rest is shown', async () => {
  const lines = await readStartFacts(pretendBox({files: {
    'home/hybroad/local.rc': 'cd /root\n'.repeat(500), 'dev/mmcblk0boot0': 'STARTUP x\0'.repeat(500),
    'proc/bcmdriver/meminfo': 'heap\n'.repeat(500)}}))
  has(lines, 'STARTUP in the boot program: found (500 lines)')
  has(lines, 'Start script /home/hybroad/local.rc: 480 more lines')
  assert.ok(lines.length < 120, String(lines.length))
})

test('the commands parse as shell and only read', () => {
  for (const command of startFactsCommands()) {
    assert.equal(spawnSync('sh', ['-n', '-c', command]).status, 0)
    assert.doesNotMatch(command.replaceAll('2>/dev/null', ''), />|\b(dd|rm|mv|mount|insmod)\b|-env/)
  }
})

const memoryStop = () => Object.assign(new Error('stop'), {code: 'memory-setting', olderBox: {mac: MAC},
  advice: 'Nothing was changed.', boxDetails: ['first']})
const MD5 = '0123456789abcdef0123456789abcdef'
const CHECKED = ['FREETVBOXD MAKER_PLACE NAME=window STATE=confirmed AT=236 USUAL=236',
  'FREETVBOXD MAKER_PLACE NAME=clock STATE=moved AT=260 USUAL=252',
  'FREETVBOXD MAKER_SIZE NAME=cec BYTES=52 USUAL=52 FITS=1',
  'FREETVBOXD MAKER_SIZE NAME=format BYTES=60 USUAL=56 FITS=0', 'FREETVBOXD MAKER_MISMATCH=none', 'LIBRARY_CHECK DONE=1']
const libraryShell = (output = CHECKED.join('\n')) => {
  const log = []
  return {log, upload: async ({path: file}) => { log.push(`upload ${file}`) }, run: async (command) => {
    log.push(command)
    if (command.startsWith('md5sum')) return {code: 0, output: `${MD5}  /home/hybroad/lib/libzebra.so`}
    return {code: 0, output: command.startsWith('LD_LIBRARY_PATH') ? output : ''}
  }}
}
const COMPAT = {required: {libraries: {}}, libraryCheck: Buffer.from('x')}

const stopWith = (shell, more = {}) => withLibraryFacts({shell, compat: COMPAT, ...more,
  work: async () => { throw memoryStop() }}).catch((error) => error)

test('the stop at the memory setting gets the library check, and stays the same stop', async () => {
  const shell = libraryShell()
  const error = await stopWith(shell)
  assert.deepEqual([error.message, error.code, error.olderBox, error.advice, error.boxDetails[0]],
    ['stop', 'memory-setting', {mac: MAC}, 'Nothing was changed.', 'first'])
  for (const line of [`Library file /home/hybroad/lib/libzebra.so: checksum ${MD5}`,
    'Library functions: 0 libraries checked, 0 missing', 'Library check: passed',
    'Library check, positions: 1 confirmed, 1 not', 'Library check, position: clock is moved, at 260, usually 252',
    'Library check, sizes: 1 fit, 1 don\'t', 'Library check, size: NAME=format BYTES=60 USUAL=56 FITS=0']) {
    has(error.boxDetails, line)
  }
  assert.match(shell.log.at(-1), /^rm -f \/tmp\/freetvbox-library-check/)
})

for (const [name, shell, options, line] of [
  ['gives no answer', libraryShell(''), {}, /^Library check: not finished \(the library check gave no answer\)/],
  ['loses the connection', {run: async () => { throw new Error('closed') }, upload: async () => { throw new Error('closed') }}, {},
    /^Library check: not finished \(closed\)/],
  ['takes too long', {run: () => new Promise(() => {}), upload: () => new Promise(() => {})}, {limitMs: 20},
    /^Library check: could not be read \(the check took too long\)/],
  ['has no program', libraryShell(), {compat: {}}, /^Library functions: not checked/]]) {
  test(`a library check that ${name} keeps the stop and says so`, async () => {
    const error = await stopWith(shell, options)
    assert.deepEqual([error.message, error.code, error.olderBox], ['stop', 'memory-setting', {mac: MAC}])
    assert.ok(error.boxDetails.some((text) => line.test(text)), error.boxDetails.join('\n'))
  })
}

test('a stop inside a step of the window gets the library check too', async () => {
  const cause = memoryStop()
  const step = Object.assign(new Error('Check the box'), {cause})
  const error = await withLibraryFacts({shell: libraryShell(), compat: COMPAT,
    work: async () => { throw step }}).catch((caught) => caught)
  assert.equal(error, step)
  has(cause.boxDetails, 'Library check: passed')
})

test('another stop does not start the library check', async () => {
  const shell = libraryShell()
  const failure = new Error('other')
  await assert.rejects(withLibraryFacts({shell, compat: COMPAT, work: async () => { throw failure }}), failure)
  assert.deepEqual(shell.log, [])
  assert.ok((await readLibraryFacts({shell, compat: COMPAT})).length > 3)
})

test('a report of a box that is gone holds the earlier facts and names the missing parts', async () => {
  const beforeRestart = await readStartFacts(pretendBox())
  const report = await makeFailureReport({shell: null, fingerprint: {}, reason: 'x', beforeRestart})
  assert.deepEqual(report.beforeRestart, beforeRestart)
  assert.match(report.box, /^The box could not be reached after the restart\. .*Missing: lastRecordingLines, libraries, .*bootLog/)
  assert.doesNotMatch(report.box, /bootSettings|startFacts/)
  assert.match((await makeFailureReport({shell: null, fingerprint: {}, beforeRestart: ['Not read: x']})).box, /startFacts/)
})

test('a long report still fits in a post, and keeps every fact of the start', () => {
  const lines = (count) => Array.from({length: count}, (_, index) => `line ${index} ${'x'.repeat(100)}`)
  const report = {details: {bootSettings: lines(60), startFacts: lines(110), lastLines: lines(400)},
    libraryFacts: lines(30), log: lines(400).join('\n')}
  const text = reportText({report})
  assert.ok(inCodeBlock(text).length < 65536)
  const kept = JSON.parse(text)
  assert.deepEqual([kept.details.bootSettings, kept.details.startFacts, kept.libraryFacts],
    [report.details.bootSettings, report.details.startFacts, report.libraryFacts])
})

test('the details to copy hold every fact of a stop, in a post that GitHub takes', () => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'stop-details-'))
  const runLog = createRunLog({folder, version: '1.0.16'})
  runLog.start('check')
  const facts = Array.from({length: 220}, (_, index) => `fact ${index} ${'x'.repeat(80)}`)
  facts.forEach((line) => runLog.note(line))
  const text = runLog.copyText()
  assert.ok(COPY_LIMIT < 65536)
  for (const line of facts) assert.ok(text.includes(line), line)
})

const doctorOn = async (cmdline) => {
  const shell = libraryShell()
  const run = async (command) => {
    if (command.startsWith('cat /sys/class/net/eth0/address')) {
      return {code: 0, output: [MAC, 'Version 1.0.2167', cmdline, '4', '', '1', 'absent', '', '', '10.1.2.3/8'].join('@@')}
    }
    return shell.run(command)
  }
  const report = await doctor({host: 'h', connect: async () => ({...shell, run, close: () => {}}),
    readPayload: async () => ({compat: {'library-check': Buffer.from('x')}})})
  return {report, uploads: shell.log.filter((line) => line.startsWith('upload'))}
}

test('the report of a box in Service Mode has the library check, and one that runs Freetvbox gets no program', async () => {
  const waiting = await doctorOn(START)
  has(waiting.report.libraryFacts, 'Library check: passed')
  assert.equal(waiting.uploads.length, 1)
  assert.equal(Object.keys(waiting.report).at(-1), 'libraryFacts')
  assert.ok(waiting.report.details.startFacts.length > 5)
  const running = await doctorOn(`${START} LD_PRELOAD=/root/freetvbox/hook.so`)
  assert.deepEqual([running.report.libraryFacts, running.uploads], [undefined, []])
  assert.ok(running.report.details.startFacts.length > 5)
})
})
