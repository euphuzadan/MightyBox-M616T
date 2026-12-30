import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {execFileSync} from 'node:child_process'
import {DATA_DIR} from '../src/box.js'
import {makeFailureReport, readBoxDetails, saveFailureReport} from '../src/failure-report.js'
import {boxLogLines, processLines} from '../src/log-lines.js'
import {doctor, isShortReport} from '../src/manage.js'
import {closeDriveCommand} from '../src/report-drive.js'
import {bootFactsCommand} from '../src/boot-facts.js'

const LIBRARY = '/home/hybroad/lib/libzebra.so'
const MD5 = '0123456789abcdef0123456789abcdef'
const fingerprint = {identity: {model: 'M616T', factoryVersion: '1.0.1900'},
  files: {[LIBRARY]: MD5},
  libraryCheck: {ran: true, mismatch: null, places: {window: {state: 'unsure', at: 236}}}}
const LOG = ['FREETVBOXD TUNER_WORDS TAG=1 1 0 0', 'link 02:00:5e:10:20:30 password=hunter2',
  'SERIAL=XY998877 seen from 203.0.113.9',
  'FREETVBOXD GUIDE SERIES TITLE=Harbour Kids CHANNEL=Example RULE=x FOUND=1',
  'FREETVBOXD PLAYER RECORDING URL=file:///recordings/Harbour-Kids.ts RC=0',
  'FREETVBOXD VOICE HEARD="play harbour" INTENT=1 QUERY="harbour"',
  '[/input.c:684]Message:+++10ef4664', 'HOSTNAME freetvbox-2030',
  '!!! Assert at nexus/modules/transport/src/nexus_parser_band.c:186'].join('\n')
const BOOT = 'STAGE network uptime=3\nFALLBACK 169.254.32.48 added\nTELNET limited to 169.254.32.48'

const shell = {run: async (command) => {
  if (command.startsWith('md5sum')) throw new Error('Timed out')
  return {code: 0, output: command.includes('boot.log') ? BOOT
    : command.startsWith('tail') ? LOG : 'line'}
}}

test('a report holds the versions, the places, the failed part and the last lines', async () => {
  const report = await makeFailureReport({shell, fingerprint, failedPart: 'live TV',
    reason: 'no sound', parts: [{part: 'live TV', result: 'failed'}]})
  assert.equal(report.failedPart, 'live TV')
  assert.equal(report.identity.factoryVersion, '1.0.1900')
  assert.equal(report.files[LIBRARY], MD5)
  assert.equal(report.libraryCheck.places.window.state, 'unsure')
  assert.deepEqual(report.box.lastLines, ['FREETVBOXD TUNER_WORDS TAG=1 1 0 0', 'FREETVBOXD GUIDE …',
    'FREETVBOXD PLAYER …', 'FREETVBOXD VOICE …',
    '!!! Assert at nexus/modules/transport/src/nexus_parser_band.c:186'])
  assert.deepEqual(report.box.bootLog, ['STAGE network uptime=3', 'TELNET limited to ********'])
  assert.deepEqual(report.box.libraries, ['Not read: Timed out'])
})

const REMOTE = 'Button presses: 0\nFREETVBOXD INPUT NOT_TRANSLATED REMOTE=4664'
const logOf = (name) => Array.from({length: 600}, (_, line) => `FREETVBOXD STALL RUN=${name} LINE=${line}`)
  .concat('FREETVBOXD VOICE HEARD="play harbour"', '[/input.c:684]Message:+++10ef4664',
    'TELNET limited to 203.0.113.9').join('\n')
const crashedBox = {run: async (command) => ({code: 0, output: answerOf(command)}), close: () => {}}
const answerOf = (command) => {
  if (command.includes('Button presses')) return REMOTE
  if (command.includes('share/keymap')) return 'keymap_one\nkeymap_two'
  if (command.startsWith('md5sum')) return `${MD5}  ${LIBRARY}`
  if (command.includes('watchdog.log')) return '2026-12-27 18:00:00 WATCHDOG restarted 203.0.113.9'
  const log = /^tail .*freetvboxd\.(?:(previous|older)\.)?log/.exec(command)
  if (log) return logOf(log[1] ?? 'last')
  return command.includes('@@') ? '@@'.repeat(9) : ''
}

test('a report holds the log of two starts ago, with the same filter and size', async () => {
  const {earlierLines, olderLines} = await readBoxDetails(crashedBox)
  assert.match(olderLines.join('\n'), /RUN=older LINE=599/)
  assert.equal(olderLines.length, 60)
  assert.deepEqual(olderLines, earlierLines.map((line) => line.replace('previous', 'older')))
  assert.doesNotMatch(olderLines.join('\n'), /harbour|10ef4664/)
})

test('a report holds the button presses, the unknown remotes and the keymap names', async () => {
  const {remote, keymaps} = await readBoxDetails(crashedBox)
  assert.deepEqual(remote, REMOTE.split('\n'))
  assert.deepEqual(keymaps, ['keymap_one', 'keymap_two'])
})

test('a report holds the picture in picture lines of the last three starts whole', async () => {
  const lines = ['FREETVBOXD OUTPUT SET HD=5 SD=1 RC=0 NOW_HD=5 NOW_SD=1',
    'FREETVBOXD PIP PLACE TILE=1 RECT=1254,90 576x324 Z=1 RC=0',
    'FREETVBOXD PIP HEALTH TILE=0 RC=0 STILL_MS=8000 STARTED=1 PTS=900 FIFO=10/20 DECODED=5 ' +
      'DISPLAYED=5 ERRORS=1 OVERFLOWS=2 UNDERFLOWS=0 WATCHDOGS=1',
    'FREETVBOXD PIP FROZEN BIG=0 BIG_STILL_MS=8000 WINDOW_STILL_MS=0 SHARED=0']
  assert.deepEqual(boxLogLines(lines.join('\n')), lines)
  assert.deepEqual(boxLogLines('FREETVBOXD PIPE NAME=x\nFREETVBOXD OUTPUT TV="Lounge"'),
    ['FREETVBOXD PIPE …', 'FREETVBOXD OUTPUT …'])
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'pip-lines-'))
  const names = ['freetvboxd.older.log', 'freetvboxd.previous.log', 'freetvboxd.log']
  for (const [index, name] of names.entries()) {
    await fs.writeFile(path.join(directory, name),
      `FREETVBOXD VOICE HEARD="play harbour"\nFREETVBOXD PIP STEP START_AUDIO\n${lines[index]}\n`)
  }
  const box = {run: async (command) => ({code: 0, output: command.startsWith('{ grep -haE')
    ? execFileSync('sh', ['-c', command.replaceAll(DATA_DIR, directory)], {encoding: 'utf8'}) : ''})}
  const {lastPictureInPictureLines} = await readBoxDetails(box)
  await fs.rm(directory, {recursive: true})
  assert.deepEqual(lastPictureInPictureLines, lines.slice(0, 3))
})

const LIBRARY_LOGS = {
  'freetvboxd.older.log': ['FREETVBOXD MAKER_SIZE NAME=cec BYTES=52 USUAL=52 FITS=1',
    '### Error at nexus/modules/sage/src/nexus_sage_module.c:984',
    '[/decoder.c:7700]Warning:Audio decoder pts error, error count 1'],
  'freetvboxd.previous.log': ['FREETVBOXD MAKER_SIZE NAME=BSA_AvOpenInit BYTES=0 USUAL=9 FITS=1',
    'FREETVBOXD MAKER_SIZE NAME=cec BYTES=52 USUAL=52 FITS=1',
    '### Error at magnum/portinginterface/hsm/src/common/bhsm_misc.c:340',
    '[/decoder.c:7700]Warning:Audio decoder pts error, error count 2'],
  'freetvboxd.log': ['FREETVBOXD MAKER_SIZE NAME=window BYTES=172 USUAL=172 FITS=1',
    '### Error at nexus/modules/sage/src/nexus_sage_module.c:984',
    '[/decoder.c:8042]Message:\tECM PID = 0x1fff',
    '[/translate_key.c:310]Warning:Wild IR code 0x10ef4664',
    '[/decoder.c:9]Error:open /tmp/sda1/recordings/Harbour-Kids.ts',
    '[/decoder.c:10]Error:tune Harbour Kids 203.0.113.9 02:00:5e:10:20:30',
    '[/decoder.c:11]Error:Harbour Kids, channel 7',
    '### Error at /recordings/Harbour-Kids.ts',
    '### Error at nexus/a.c:1 FREETVBOXD VOICE HEARD="play harbour"',
    ...Array.from({length: 400}, (_, count) =>
      `[/decoder.c:7700]Warning:Audio decoder pts error, error count ${count + 3}`),
    '[/decoder.c:8104]Warning:Audio decoder underflow, num is 1',
    '[/decoder.c:7806]Warning:Main video decoder fifo underflow, underflow num 0'],
}

const boxWithLogs = async (logs) => {
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'library-lines-'))
  for (const [name, lines] of Object.entries(logs)) {
    await fs.writeFile(path.join(directory, name), `${lines.join('\n')}\n`)
  }
  const run = async (command) => /^(\{ )?grep -haE /.test(command)
    ? {code: 0, output: execFileSync('sh', ['-c', command.replaceAll(DATA_DIR, directory)],
      {encoding: 'utf8'})}
    : crashedBox.run(command)
  return {run, close: () => {}, directory}
}

test('a report holds the part sizes and the video library errors of the last three starts', async () => {
  const box = await boxWithLogs(LIBRARY_LOGS)
  const report = await makeFailureReport({shell: box, fingerprint, failedPart: 'live TV',
    reason: 'no picture'})
  const doctorReport = await doctor({host: '192.168.1.51', connect: async () => box})
  await fs.rm(box.directory, {recursive: true})
  assert.deepEqual(report.box.lastPictureInPictureLines, ['BSA_AvOpenInit BYTES=0 USUAL=9',
    'cec BYTES=52 USUAL=52', 'window BYTES=172 USUAL=172']
    .map((size) => `FREETVBOXD MAKER_SIZE NAME=${size} FITS=1`))
  assert.deepEqual(doctorReport.details.lastPictureInPictureLines, report.box.lastPictureInPictureLines)
  assert.deepEqual(report.box.videoLibraryErrorLines, [
    '### Error at magnum/portinginterface/hsm/src/common/bhsm_misc.c:340',
    '### Error at nexus/modules/sage/src/nexus_sage_module.c:984',
    '[/decoder.c:9]Error: …',
    '[/decoder.c:10]Error: …',
    '[/decoder.c:11]Error: …',
    '[/decoder.c:7700]Warning:Audio decoder pts error, error count 402',
    '[/decoder.c:8104]Warning:Audio decoder underflow, num is 1',
    '[/decoder.c:7806]Warning:Main video decoder fifo underflow, underflow num 0'])
  assert.deepEqual(doctorReport.details.videoLibraryErrorLines, report.box.videoLibraryErrorLines)
  assert.doesNotMatch(JSON.stringify([report, doctorReport.details]),
    /harbour|10ef4664|203\.0\.113\.9|02:00:5e|ECM PID/i)
})

test('a report holds only the last 20 video library errors, apart from the PIP lines', async () => {
  const pip = 'FREETVBOXD PIP PLACE TILE=1 RECT=1254,90 576x324 Z=1 RC=0'
  const errors = Array.from({length: 30}, (_, line) =>
    `### Error at nexus/modules/sage/src/nexus_sage_module.c:${line}`)
  const box = await boxWithLogs({'freetvboxd.log': [pip, ...errors]})
  const {lastPictureInPictureLines, videoLibraryErrorLines} = await readBoxDetails(box)
  await fs.rm(box.directory, {recursive: true})
  assert.deepEqual(lastPictureInPictureLines, [pip])
  assert.deepEqual(videoLibraryErrorLines, errors.slice(-20))
})

test('a report keeps the lines that decide why a remote does nothing or a crash happens', () => {
  const lines = ['FREETVBOXD INPUT FETCH_KEYMAP=added RAW_BUTTON=missing',
    'FREETVBOXD INPUT LAYOUT=proven',
    'FREETVBOXD CRASH SIGNAL=11 AT=0 FROM=program+3fc48']
  assert.deepEqual(boxLogLines(lines.join('\n')), lines)
})

test('doctor holds the same box details as a report, with no secrets', async () => {
  const report = await doctor({host: '192.168.1.51', connect: async () => crashedBox})
  const text = JSON.stringify(report)
  assert.deepEqual(report.details.remote, REMOTE.split('\n'))
  assert.deepEqual(report.details.keymaps, ['keymap_one', 'keymap_two'])
  assert.match(report.details.olderLines.join('\n'), /RUN=older/)
  assert.match(report.details.earlierLines.join('\n'), /RUN=previous/)
  assert.deepEqual(report.details.watchdogLog, ['2026-12-27 18:00:00 WATCHDOG restarted ********'])
  assert.deepEqual(report.details.libraries, [`${MD5}  ${LIBRARY}`])
  assert.deepEqual(report.channels.frequencies, [])
  assert.equal(text.split('RUN=last LINE=599').length, 2)
  assert.doesNotMatch(text, /harbour|10ef4664|203\.0\.113\.9/)
  assert.ok(text.length < 40000)
})

test('a report holds the last 60 CEC lines whole, without the names of devices', async () => {
  const arrow = 'FREETVBOXD CEC RECEIVED SRC=0 DST=4 OPCODE=44 OPERANDS=01 '
  const lines = [...Array(150).fill('FREETVBOXD CEC ACTIVE=1'), 'FREETVBOXD VOICE HEARD="play harbour"',
    'FREETVBOXD CEC CLAIM NAME=Lounge TYPE=4 LOGICAL=4 RC=0',
    'FREETVBOXD CEC RECEIVED SRC=0 DST=4 OPCODE=47 OPERANDS=4c 6f 75 6e 67 65 ', arrow]
  const box = {run: async (command) => ({code: 0, output: cecOutput({command, lines})})}
  const {lastCecLines} = await readBoxDetails(box)
  assert.equal(lastCecLines.length, 60)
  assert.equal(lastCecLines.at(-1), arrow.trim())
  assert.deepEqual(lastCecLines.slice(-3, -1), ['FREETVBOXD CEC CLAIM NAME=… TYPE=4 LOGICAL=4 RC=0',
    'FREETVBOXD CEC RECEIVED SRC=0 DST=4 OPCODE=47 OPERANDS=…'])
})

const cecOutput = ({command, lines}) => {
  if (!command.startsWith("grep -a '^FREETVBOXD CEC '")) return ''
  return lines.filter((line) => line.startsWith('FREETVBOXD CEC ')).slice(-60).join('\n')
}

const COMMANDS_THAT_WRITE = /(^|[;&|(] *)(mount|mkdir|rm|mv|cp|touch|dd|kill|killall|reboot|sync)\b|-env\b| > /

for (const word of ['DRIVE_MOUNTED', 'DRIVE_BUSY', 'DRIVE_WAITING', 'DRIVE_UNKNOWN']) {
  test(`doctor only reads, and unmounts nothing, after ${word}`, async () => {
    const commands = []
    const seen = {...crashedBox, run: async (command) => {
      commands.push(command)
      return command.includes(word) ? {code: 0, output: word} : crashedBox.run(command)
    }}
    const report = await doctor({host: '192.168.1.51', connect: async () => seen})
    assert.equal(isShortReport(report), word !== 'DRIVE_MOUNTED')
    assert.ok(commands.length > 30)
    for (const command of commands.filter((text) => text !== bootFactsCommand() && !text.includes(word))) {
      const plain = command.replace(/[0-9&]*>\s*(\/dev\/null|&[0-9])/g, '')
      assert.doesNotMatch(plain, COMMANDS_THAT_WRITE, command)
      assert.doesNotMatch(plain, /umount/, command)
    }
  })
}

const boxWith = (answer) => {
  const state = {closed: 0}
  return {state, ...crashedBox, close: () => { state.closed += 1 },
    run: async (command) => await answer(command) ?? crashedBox.run(command)}
}

test('the only request that changes something on the box is the signal check, with a tuner free', async () => {
  const posts = []
  const shell = boxWith((command) => {
    if (command.includes('-X POST')) posts.push(command)
    return command.includes('/signal/groups')
      ? {code: 0, output: JSON.stringify({tuner_free: posts.length === 0, checking: false, groups: []})} : null
  })
  await doctor({host: '192.168.1.51', connect: async () => shell})
  assert.equal(posts.length, 1)
  assert.match(posts[0], /-X POST http:\/\/127\.0\.0\.1:9990\/status\/check$/)
})

test('the names that people give their TV and devices stay out of the start logs', async () => {
  const line = 'FREETVBOXD CEC RECEIVED SRC=0 DST=4 OPCODE=47 OPERANDS=4c 6f 75 6e 67 65 '
  const shell = boxWith((command) => command.startsWith('grep -aE') && command.includes('PLAYER_START|DISPLAY_START|FRONTEND_INIT|TUNER|READY')
    ? {code: 0, output: line} : null)
  const {starts} = await doctor({host: '192.168.1.51', connect: async () => shell})
  assert.equal(starts['freetvboxd.log'], 'FREETVBOXD CEC RECEIVED SRC=0 DST=4 OPCODE=47 OPERANDS=…')
})

const openedBox = (answer = () => null) => {
  const commands = []
  return {...boxWith((command) => {
    commands.push(command)
    return command.includes('DRIVE_OPENED') ? {code: 0, output: 'DRIVE_OPENED'} : answer(command)
  }), commands}
}

test('a drive that nothing has mounted is read in our own folder, then unmounted', async () => {
  const shell = openedBox()
  const report = await doctor({host: '192.168.1.51', connect: async () => shell})
  assert.equal(report.drive, 'opened read-only')
  const opening = shell.commands.find((command) => command.includes('DRIVE_OPENED'))
  const [, folder] = /mount -t xfs -o ro,norecovery \$disk (\/tmp\/freetvbox-report-[0-9a-f]{8}) /.exec(opening)
  const later = shell.commands.slice(shell.commands.indexOf(opening) + 1)
  assert.ok(later.some((command) => command.startsWith(`tail -n 1500 ${folder}/freetvbox/freetvboxd.log`)))
  assert.ok(later.every((command) => !command.includes('/tmp/sda1')))
  assert.equal(later.filter((command) => command === closeDriveCommand(folder)).length, 1)
})

test('our own mount goes away also when the report stops part way or takes too long', async () => {
  const clock = {ms: 0}
  for (const stop of [() => { throw new Error('Odd.') }, () => { clock.ms += 200000 }]) {
    const shell = openedBox((command) => command.startsWith('md5sum') ? stop() : null)
    await doctor({host: '192.168.1.51', connect: async () => shell, now: () => clock.ms}).catch(() => {})
    assert.match(shell.commands.filter((command) => command.includes('umount')).at(-1),
      /^if grep -q ' \/tmp\/freetvbox-report-/)
    assert.equal(shell.state.closed, 1)
  }
})

test('a mount that fails gives a short report', async () => {
  const report = await doctor({host: '192.168.1.51', connect: async () => crashedBox})
  assert.equal(report.drive, 'could not be mounted')
  assert.equal(isShortReport(report), true)
})

test('doctor says that the drive is not mounted, and leaves it so', async () => {
  const unmounted = {...crashedBox, run: async (command) => command.startsWith('[ -b /dev/sda1 ]')
    ? {code: 0, output: 'present'} : crashedBox.run(command)}
  const {storage} = await doctor({host: '192.168.1.51', connect: async () => unmounted})
  assert.deepEqual(storage, {ok: false, reason: 'not-mounted', device: '/dev/sda1'})
})

test('doctor keeps the rest of the report when one part cannot be read', async () => {
  const shell = boxWith((command) => {
    if (command.includes('wifi.log')) throw new Error('Timed out')
  })
  const report = await doctor({host: '192.168.1.51', connect: async () => shell})
  assert.equal(report.wifiLog, 'Not read: Timed out')
  assert.deepEqual(report.details.remote, REMOTE.split('\n'))
  assert.equal(shell.state.closed, 1)
})

test('doctor stops when the box goes away, and closes its connection', async () => {
  const shell = boxWith((command) => command === 'true' ? {code: 255, output: '', error: new Error('gone')} : null)
  await assert.rejects(doctor({host: '192.168.1.51', connect: async () => shell}),
    {code: 'connect', message: 'The box stopped answering.'})
  assert.equal(shell.state.closed, 1)
})

test('doctor stops when another box has the address', async () => {
  const shell = boxWith((command) => command.startsWith('cat /sys/class/net/eth0/address; echo')
    ? {code: 0, output: ['0c:56:5c:00:00:01', ...Array(9).fill('')].join('\n@@\n')} : null)
  await assert.rejects(doctor({host: '192.168.1.51', mac: '0c:56:5c:00:00:02', connect: async () => shell}),
    /Another box has this address now/)
  assert.equal(shell.state.closed, 1)
})

test('a slow box gives a report with the parts that were read in time', async () => {
  const clock = {ms: 0}
  const shell = boxWith((command) => { if (command.startsWith('md5sum')) clock.ms += 200000 })
  const report = await doctor({host: '192.168.1.51', connect: async () => shell, now: () => clock.ms})
    .catch((error) => error)
  assert.match(report.message ?? report.processes, /took too long to answer/)
})

const PROCESSES = ['UID        PID  PPID  C STIME TTY          TIME CMD',
  'root      1490     1  0 11:06 ?        00:00:00 sh /tmp/sda1/freetvbox/watchdog.sh run freetvboxd',
  'root      1533  1501  7 Dec28 ?      1-00:13:06 /tmp/sda1/freetvbox/freetvboxd',
  'root      2001  1533  0 11:07 ?        00:00:01 freetvbox-web --scan-ads /recordings/Harbour Street.ts',
  'root      2002  1533  0 11:07 ?        00:00:01 freetvbox-games --play-game /roms/My Game.gba',
  'root      2003  1533  0 11:07 ?        00:00:01 freetvbox-media probe http://user:key@example.com/live',
  'root      2004  1479  0 11:07 ?        00:00:00 /home/hybroad/bin/wl -i wlan0 join Smith Family imode bss',
  'root      2005  1479  0 11:07 ?        00:00:00 sh -c echo "Harbour Street"', 'Harbour Street']

test('the process list names the programs, with no titles, stream addresses or Wi-Fi name', async () => {
  const lines = processLines(PROCESSES.join('\n'))
  assert.deepEqual(lines.slice(0, 3), PROCESSES.slice(0, 3))
  assert.match(lines[3], /freetvbox-web …$/)
  assert.match(lines[6], /\/wl …$/)
  assert.doesNotMatch(lines.join('\n'), /Harbour|My Game|example\.com|Smith/)
  const shell = boxWith((command) => command.startsWith('ps -ef') ? {code: 0, output: PROCESSES.join('\n')} : null)
  const report = await doctor({host: '192.168.1.51', connect: async () => shell})
  assert.equal(report.processes, lines.join('\n'))
})

test('a report holds no password, serial number, MAC or public address', async () => {
  const text = JSON.stringify(await makeFailureReport({shell, fingerprint, reason: 'x'}))
  for (const secret of ['hunter2', 'XY998877', '5e:10', '2030', '203.0.113.9', 'arbour',
    '4664', '32.48']) {
    assert.ok(!text.includes(secret), secret)
  }
})

test('a box that is gone still gives a report', async () => {
  const report = await makeFailureReport({shell: null, fingerprint, reason: 'gone'})
  assert.match(report.box, /could not be reached/)
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-report-'))
  const file = await saveFailureReport({report, directory})
  assert.match(path.basename(file), /^freetvbox-report-1\.0\.1900-\d{14}\.json$/)
  assert.equal(JSON.parse(await fs.readFile(file, 'utf8')).reason, 'gone')
  await fs.rm(directory, {recursive: true})
})
