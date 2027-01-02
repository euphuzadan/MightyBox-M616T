import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {execFileSync} from 'node:child_process'
import {DATA_DIR} from '../src/box.js'
import {makeFailureReport, readBoxDetails, saveFailureReport} from '../src/failure-report.js'
import {boxLogLines, cecLines, processLines, startLines} from '../src/log-lines.js'
import {redactSecrets} from '../src/redact.js'
import {doctor, isShortReport} from '../src/manage.js'
import {showLoginReport} from '../src/login-report.js'
import {readSignalReport} from '../src/signal-report.js'
import {closeDriveCommand} from '../src/report-drive.js'
import {bootFactsCommand} from '../src/boot-facts.js'
import {LIBRARY_CHECK_FILE, libraryCheckCommand} from '../src/library-check.js'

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

const pipHealth = (minute, stillMs = 20) => [0, 1].map((tile) =>
  `FREETVBOXD PIP HEALTH TILE=${tile} RC=0 STILL_MS=${stillMs} DECODED=${minute * 1500}`)
const PIP_OPENING = ['FREETVBOXD PIP COMMAND KIND=0 ID=4 VALUE=1 TARGET=tv OPEN=0 AT_MS=5000',
  'FREETVBOXD PIP DECODER TILE=0 SIZE=1920x1088 HANDLE=0x1 AT_MS=5010',
  'FREETVBOXD PIP WINDOW TILE=1 HANDLE=0x2 CONNECTOR=0x3 ADD_INPUT=0 AT_MS=5020',
  'FREETVBOXD PIP PLACE TILE=0 RECT=0,0 3840x2160 Z=0 RC=0 AT_MS=5030']
const OUTPUT_4K = 'FREETVBOXD OUTPUT START SETTING=unchosen LISTS_1080P=2 LISTS_1080I=2 LISTS_720P=2 ' +
  'KEPT=2160p50'

const pipLinesOf = async (logs) => {
  const box = await boxWithLogs(logs)
  const {lastPictureInPictureLines} = await readBoxDetails(box)
  await fs.rm(box.directory, {recursive: true})
  return lastPictureInPictureLines
}

test('a report holds the last opening of the small picture after an hour of health lines', async () => {
  const minutes = Array.from({length: 60}, (_, minute) => pipHealth(minute)).flat()
  const lines = await pipLinesOf({'freetvboxd.log': [OUTPUT_4K, ...PIP_OPENING, ...minutes]})
  assert.deepEqual(lines, [OUTPUT_4K, ...PIP_OPENING, ...pipHealth(0), ...pipHealth(59)])
})

test('a report holds the opening and the output format after many later lines', async () => {
  const moves = Array.from({length: 300}, (_, move) => `FREETVBOXD PIP MOVE ONE_UPDATE HOLD_RC=${move}`)
  const lines = await pipLinesOf({'freetvboxd.log': [OUTPUT_4K, ...PIP_OPENING, ...moves]})
  assert.deepEqual(lines.slice(0, 5), [OUTPUT_4K, ...PIP_OPENING])
  assert.equal(lines.at(-1), moves.at(-1))
  assert.ok(lines.length < 100)
})

test('a report holds each health line of a small picture that stands still', async () => {
  const lines = await pipLinesOf({'freetvboxd.log': [...PIP_OPENING, ...pipHealth(0),
    ...pipHealth(1, 3100), ...pipHealth(2), ...pipHealth(3)]})
  assert.deepEqual(lines, [...PIP_OPENING, ...pipHealth(0), ...pipHealth(1, 3100), ...pipHealth(3)])
})

test('a report holds the start and the way back to 4K after many later lines', async () => {
  const back = ['FREETVBOXD OUTPUT TRY SETTING=1080p HZ=50 FROM=2160p50 TO=1080p50',
    'FREETVBOXD OUTPUT REVERT TO=2160p50 FAILED=0 NEXT_WAIT_MS=0',
    'FREETVBOXD OUTPUT TIMEOUT FORMAT=2160p50 REVERTED=1']
  const start = [OUTPUT_4K, ...back]
  assert.deepEqual(await pipLinesOf({'freetvboxd.log': start}), start)
  const moves = Array.from({length: 300}, (_, move) => `FREETVBOXD PIP MOVE HOLD_RC=${move}`)
  const lines = await pipLinesOf({'freetvboxd.log': [...start, ...moves]})
  assert.deepEqual(lines.slice(0, 2), [OUTPUT_4K, back[2]])
})

test('a report holds the format that a person kept, without the name of the TV', async () => {
  const kept = 'FREETVBOXD OUTPUT KEPT SETTING=1080p FORMAT=1080p50'
  const lines = await pipLinesOf({'freetvboxd.log': [OUTPUT_4K,
    'FREETVBOXD OUTPUT TV CONNECTED MAKER=ABC MODEL=LOUNGE', kept]})
  assert.deepEqual(lines, [OUTPUT_4K, kept])
})

test('a report keeps the lines that tell why the picture of a recording or live TV went away', () => {
  const lines = ['FREETVBOXD PLAYER GROWING LENGTH_MS=60000 WRITTEN=1 FED=1',
    'FREETVBOXD PLAYER GROWING FEED_REFUSED OFFSET=42112 KNOWN=1',
    'FREETVBOXD PLAYER WAITS_FOR_MORE AT_MS=61000 LENGTH_MS=62000 RC=0',
    'FREETVBOXD PLAYER STREAM_OPEN AT_MS=5 FROM_MS=1 BEHIND_MS=4 TARGETED=0 RC=0',
    'FREETVBOXD PLAYER SWITCH_BEGIN AT_MS=5 HOLD_RC=-1',
    'FREETVBOXD PLAYER STREAM_TICK POSITION_MS=9 PAUSED=0 RESTARTED=1 PTS=4',
    'FREETVBOXD TIMESHIFT NO_DATA MS=2100', 'FREETVBOXD TIMESHIFT DISK_LOW FREE_MB=900 STOPPING']
  assert.deepEqual(boxLogLines(lines.join('\n')), lines)
  assert.deepEqual(boxLogLines('FREETVBOXD PLAYER STREAM_TICK POSITION_MS=9 RESTARTED=0 PTS=4'),
    ['FREETVBOXD PLAYER …'])
  assert.deepEqual(boxLogLines('FREETVBOXD PLAYER RECORDING URL=file:///recordings/Harbour.ts RC=0'),
    ['FREETVBOXD PLAYER …'])
})

const OPENING = ['FREETVBOXD PLAYER SWITCH_BEGIN AT_MS=22626947 HOLD_RC=0',
  'FREETVBOXD PLAYER FILE_READS=812 SPACED=3',
  'FREETVBOXD PLAYER RECORDING URL=file:///recordings/PLAYER SKIP Harbour Kids.ts RC=0',
  'FREETVBOXD PLAYER PICTURE_SETTLED AT_MS=22627296 SHOWN=1 WAITED_MS=300 SWITCH_MS=349 PTS=2924349088 ' +
    'TARGETED=0 TARGET_PTS=0 ERROR_MS=0 START_PTS_RC=0 UNFREEZE=0',
  'FREETVBOXD PLAYER SWITCH_END AT_MS=22627290 MODE_RC=0 OUTPUTS_KEPT=2',
  'FREETVBOXD PLAYER MOTION AT_MS=22628346 SINCE_KEY_MS=1399 HELD_MS=1050 FROM_PTS=1 PTS=2 STEP_MS=40',
  'FREETVBOXD PLAYER RESTARTED_HERE AT_MS=695620 STOP_RC=0 FAILED=0 CAUSE=old_end',
  'FREETVBOXD PLAYER GROWING LENGTH_MS=695600 WRITTEN=1 FED=1 AT_MS=22628400 LIBRARY=3056f1b8']
const SHOWN_OPENING = OPENING.filter((line) => !line.includes('URL='))
const START_RECORDING = 'FREETVBOXD PLAYER RECORDING URL=file:///recordings/Harbour-Kids.ts RC=0'
const LIVE_SWITCH = [...OPENING.filter((line) => /SWITCH_|SETTLED|MOTION/.test(line)),
  'FREETVBOXD PLAYER START TUNER=1 FREQUENCY=627500000 RC=0', 'FREETVBOXD PLAYER LIVE_RETURN REASON=X HELD=0 RC=0']

const recordingLinesOf = async (logs) => {
  const box = await boxWithLogs(logs)
  const {lastRecordingLines} = await readBoxDetails(box)
  await fs.rm(box.directory, {recursive: true})
  return lastRecordingLines
}

test('a report holds the last lines of recordings from three starts, with no title', async () => {
  const older = 'FREETVBOXD PLAYER RESTARTED_HERE AT_MS=5 STOP_RC=0 FAILED=0'
  const lines = await recordingLinesOf({'freetvboxd.older.log': [older], 'freetvboxd.previous.log': ['x'],
    'freetvboxd.log': [START_RECORDING, ...OPENING, 'FREETVBOXD KEY CODE=5', 'FREETVBOXD VOICE HEARD="x"']})
  assert.deepEqual(lines, [older, ...SHOWN_OPENING])
  assert.deepEqual(redactSecrets(lines), lines)
})

test('an opening stays in the report after an hour of other channels and skips', async () => {
  const skip = 'FREETVBOXD PLAYER SKIP DELTA_MS=30000 FROM_MS=1 TO_MS=30001 RC=0'
  const lines = await recordingLinesOf({'freetvboxd.log': [START_RECORDING, ...OPENING,
    ...Array(60).fill(LIVE_SWITCH).flat()]})
  assert.deepEqual(lines, [...SHOWN_OPENING, ...LIVE_SWITCH.slice(0, 4)])
  const skipped = await recordingLinesOf({'freetvboxd.log': [START_RECORDING, ...OPENING, ...Array(300).fill(skip)]})
  assert.equal(skipped.length, 40)
  assert.deepEqual(skipped.slice(0, 2), OPENING.slice(-2))
})

test('a report of a box with no recording lines has an empty list', async () => {
  assert.deepEqual(await recordingLinesOf({'freetvboxd.log': LIVE_SWITCH.slice(-1)}), [])
})

test('a report keeps each line about a recording, and masks only the one with the title', () => {
  const lines = [...SHOWN_OPENING, 'FREETVBOXD PLAYER ENDED_BEFORE_IT_BEGAN TRY=1 AT_MS=5',
    'FREETVBOXD PLAYER TEMPO_STUCK CHOSEN=150 PTS=5 USES=1',
    'FREETVBOXD PLAYER SKIP DELTA_MS=-10000 FROM_MS=20000 TO_MS=10000 RC=0']
  assert.deepEqual(boxLogLines(lines.join('\n')), lines)
  assert.deepEqual(boxLogLines(START_RECORDING), ['FREETVBOXD PLAYER …'])
})

const PLAYER_LINES = ['DOLBY BEFORE AC3=0 DDP=0', 'DOLBY OFF AC3_AND_EAC3_CHANNELS_CAN_BE_SILENT',
  'SURROUND_SOUND REASON=START CHOICE=stereo_only HDMI_MODE=0 PCM_ACTIVE=1',
  'START TUNER=1 FREQUENCY=627500000 BAND=1 VIDEO=4600/H264 AUDIO=4602/AAC-LATM PCR=4600 RC=0',
  'STALLED CALL=SEEK WAITED_MS=5 PLAN=AFTER_UPDATE ENDS_AT=0 RESTARTS=0', 'RESCUE SAVE_FAILED',
  'RECORDING_TRACKS RC=0 AUDIO=1 TELETEXT=4605 PAGE=8a1 ONLY_SOUND=0',
  'TEMPO_ALLOWED=1 HEIGHT=720 RATE_CODE=3', 'MOTION STILL_MS=5 ACTION=START_AGAIN MEDIA=live FIFO=1/2',
  'MOTION START_AGAIN RC=0', 'MOTION BACK PTS=5',
  'LIVE_RETUNE SERVICE=0123456789abcdef0123456789abcdef DECODER_REOPENED=0',
  'LIVE_RETURN REASON=CAUGHT_UP HELD=0 RC=0', 'RESTARTED_HERE AT_MS=5 STOP_RC=0 FAILED=0 CAUSE=old_end',
  'GROWING LENGTH_MS=5 WRITTEN=1 FED=1 AT_MS=5 LIBRARY=3056f1b8', 'GROWING ENDED LENGTH_MS=5',
  'GROWING REFUSED RC=-200', 'GROWING FEED_REFUSED OFFSET=5 KNOWN=1', 'GROWING FEED_BEGINS OFFSET=5',
  'WAITS_FOR_MORE AT_MS=5 LENGTH_MS=6 RC=0', 'PLAYS_ON AT_MS=5 LENGTH_MS=6 RC=0',
  'STREAM_OPEN AT_MS=5 RC=0', 'SHIFT_OPEN SEGMENT=1 RC=0', 'SWITCH_BEGIN AT_MS=5 HOLD_RC=-1',
  'SWITCH_END AT_MS=5 MODE_RC=0 OUTPUTS_KEPT=2', 'PICTURE_SETTLED AT_MS=5 SHOWN=1',
  'SKIP DELTA_MS=-10000 FROM_MS=5 TO_MS=0 RC=0', 'TEMPO_STUCK CHOSEN=150 PTS=5 USES=1',
  'FILE_READS=812 SPACED=3', 'ENDED_BEFORE_IT_BEGAN TRY=1 AT_MS=5',
  'STREAM_TICK POSITION_MS=9 RESTARTED=1 PTS=4'].map((words) => `FREETVBOXD PLAYER ${words}`)
const OTHER_LINES = ['MAKER_START RC=0', 'TUNER TAG=1 PARSER_BAND=1', 'PIP PLACE TILE=1 RC=0',
  'OUTPUT SET HD=5 SD=1', 'INPUT LAYOUT=proven', 'CRASH SIGNAL=11', 'TIMESHIFT NO_DATA MS=5',
  'STALL RUN=1'].map((words) => `FREETVBOXD ${words}`)
const PRIVATE_WORDS = ['VOICE HEARD="secret words"', 'GUIDE SERIES TITLE=Secret Show CHANNEL=Example',
  'AD_SCAN STARTED PID=1 PATH=/recordings/Secret-Show.ts', 'PLAYER RECORDING URL=file:///Secret.ts RC=0']

test('a player line in its usual shape stays whole', () => {
  assert.deepEqual(boxLogLines(PLAYER_LINES.join('\n')), PLAYER_LINES)
  assert.deepEqual(boxLogLines(OTHER_LINES.join('\n')), OTHER_LINES)
})

const DIRTY_LOG = PRIVATE_WORDS.flatMap((words) => [
  'INPUT RESULT=5', 'CHANNEL SCAN DROP FREQUENCY=5 RC=0', 'SIGNAL_CHECK TUNER=1 STATE=1', 'PREEMPT TUNER=1 GUIDE_GRAB',
  'TVHEADEND_LOGINS ADMIN=created', 'TIMESHIFT NO_DATA MS=5', 'TUNER TAG=1', 'PIP PLACE TILE=1 RC=0', 'OUTPUT SET HD=5',
  'CRASH SIGNAL=11', 'STALL RUN=1', 'CEC ACTIVE=1', 'PLAYER SKIP RC=0', 'READY HTTP=1'].flatMap((start) => [
  `FREETVBOXD ${start}FREETVBOXD ${words}`, `FREETVBOXD ${start}${words}`, `FREETVBOXD FREETVBOXD ${start}${words}`,
  `FREETVBOXD ${words}FREETVBOXD ${start}`, `${words}FREETVBOXD ${start}`])).join('\n')
const CLEAN_LINE = 'FREETVBOXD INPUT LAYOUT=proven'
const dirtyBox = () => {
  const read = []
  return {read, close: () => {}, run: async (command) => {
    if (command.includes('/signal/groups')) return {code: 0, output: '{"tuner_free":false,"groups":[]}'}
    if (!/freetvboxd[.\w]*\.log|FREETVBOXD|\$name/.test(command)) return crashedBox.run(command)
    read.push(command)
    return {code: 0, output: `${DIRTY_LOG}\n${CLEAN_LINE}`}
  }}
}

test('every part of a report that reads our log leaves the private words out, before the last mask too', async () => {
  const box = dirtyBox()
  const details = await readBoxDetails(box)
  assert.doesNotMatch(JSON.stringify(details), /secret/i)
  assert.ok(details.remote.includes(CLEAN_LINE))
  const {log} = await readSignalReport({shell: box, pause: async () => {}})
  assert.doesNotMatch(log.join(), /secret/i)
  assert.ok(log.includes(CLEAN_LINE))
  const count = box.read.length
  const report = await doctor({host: '192.168.1.51', connect: async () => box})
  assert.ok(box.read.length > 2 * count, 'the start logs are read as well')
  assert.doesNotMatch(JSON.stringify(report), /secret/i)
})

test('the last mask of a report also hides the words of a log line that no part has masked', () => {
  const lines = DIRTY_LOG.split('\n').filter((line) => line.split('FREETVBOXD ').length > 2)
  assert.doesNotMatch(JSON.stringify(redactSecrets({raw: lines, text: lines.join('\n')})), /secret/i)
  assert.deepEqual(redactSecrets([CLEAN_LINE, `Tuner log: ${CLEAN_LINE}`, 'https://github.com/furey/freetvbox']),
    [CLEAN_LINE, `Tuner log: ${CLEAN_LINE}`, 'https://github.com/furey/freetvbox'])
})

test('the login report leaves the words of a second log line out', async () => {
  const shown = []
  await showLoginReport({error: Object.assign(new Error('x'), {status: 401}), shell: dirtyBox(),
    ui: {info: (text) => shown.push(text)}})
  assert.doesNotMatch(shown.join(), /secret/i)
  assert.ok(shown.join().includes(CLEAN_LINE))
})

test('two lines written into one never show the words of the second', () => {
  for (const words of PRIVATE_WORDS) {
    for (const line of [...PLAYER_LINES, ...OTHER_LINES]) {
      assert.doesNotMatch(boxLogLines(`${line}FREETVBOXD ${words}`).join(), /secret/i, line)
      assert.doesNotMatch(boxLogLines(`FREETVBOXD ${line}FREETVBOXD ${words}`).join(), /secret/i, line)
    }
    for (const line of PLAYER_LINES) {
      assert.doesNotMatch(boxLogLines(`${line}${words}`).join(), /secret/i, `${line}${words}`)
      assert.doesNotMatch(boxLogLines(`${line} ${words}`).join(), /secret/i, `${line} ${words}`)
    }
    const starts = startLines(`FREETVBOXD OUTPUT SET HD=5FREETVBOXD ${words}\nFREETVBOXD READY`)
    assert.equal(starts, 'FREETVBOXD OUTPUT …\nFREETVBOXD READY')
    assert.deepEqual(cecLines(`FREETVBOXD CEC ACTIVE=1FREETVBOXD ${words}`), ['FREETVBOXD CEC …'])
  }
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

const REQUIRED = {libraries: {'/home/hybroad/lib/libbsa.so': ['BSA_Open']}}
const PROGRAM = Buffer.from('library check')
const SYMBOLS = {'required-symbols.json': Buffer.from(JSON.stringify(REQUIRED))}
const PAYLOADS = {
  'no payload': null,
  'the list of functions': {compat: SYMBOLS},
  'the library check': {compat: {...SYMBOLS, 'library-check': PROGRAM}},
}
const REMOVE_CHECK = `rm -f ${LIBRARY_CHECK_FILE} ${LIBRARY_CHECK_FILE}.part`
const readOfLibrary = (library) =>
  `dd if='${library}' bs=512 skip=0 count=1 2>/dev/null | od -v -b`
const LIBRARY_READS = Object.keys(REQUIRED.libraries).map(readOfLibrary)

for (const [payloadName, payload] of Object.entries(PAYLOADS)) {
  for (const word of ['DRIVE_MOUNTED', 'DRIVE_BUSY', 'DRIVE_WAITING', 'DRIVE_UNKNOWN']) {
    test(`doctor only reads, and unmounts nothing, after ${word}, with ${payloadName}`, async () => {
      const commands = []
      const uploads = []
      const seen = {...crashedBox, upload: async (file) => { uploads.push(file) },
        run: async (command) => {
          commands.push(command)
          return command.includes(word) ? {code: 0, output: word} : crashedBox.run(command)
        }}
      const report = await doctor({host: '192.168.1.51', connect: async () => seen,
        readPayload: async () => payload ?? Promise.reject(new Error('no payload'))})
      assert.equal(isShortReport(report), word !== 'DRIVE_MOUNTED')
      assert.ok(commands.length > 30)
      const hasCheck = Boolean(payload?.compat['library-check'])
      assert.deepEqual(uploads,
        hasCheck ? [{data: PROGRAM, path: LIBRARY_CHECK_FILE, mode: '755'}] : [])
      assert.deepEqual(commands.filter((text) => LIBRARY_READS.includes(text)),
        payload ? LIBRARY_READS : [])
      assert.equal(commands.filter((text) => text === libraryCheckCommand()).length, +hasCheck)
      assert.equal(commands.filter((text) => text === REMOVE_CHECK).length, +hasCheck)
      const expected = [bootFactsCommand(), REMOVE_CHECK, ...LIBRARY_READS]
      for (const command of commands.filter((text) => !expected.includes(text) && !text.includes(word))) {
        const plain = command.replace(/[0-9&]*>\s*(\/dev\/null|&[0-9])/g, '').replace(/kill -[09] \$pid/g, '')
        assert.doesNotMatch(plain, COMMANDS_THAT_WRITE, command)
        assert.doesNotMatch(plain, /umount/, command)
      }
    })
  }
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
