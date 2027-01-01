import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readSignalReport} from '../src/signal-report.js'
import {redactSecrets} from '../src/redact.js'

const group = (mhz, names, strength, errors) => ({frequency: mhz * 1e6, names, name: names,
  channels: 4, checked: true, checked_seconds_ago: 2, locked: true, strength, errors})
const GROUPS = [group(184.5, 'SBS ONE', 86, 0), group(571.5, '7 Brisbane', 56, 5000),
  group(578.5, 'SBS ONE', 55, 3486)]
const mux = (mhz, onid, tsid, facts) => ({uuid: 'a'.repeat(32), network: 'Freetvbox', onid, tsid,
  iptv_url: `http://127.0.0.1:9990/mux/${mhz * 1e6}`, enabled: true, scan_result: 1, num_svc: 8,
  num_chn: 8, ...facts})
const MUXES = [mux(578.5, 3202, 330, {scan_result: 2}), mux(571.5, 1013, 504),
  mux(184.5, 3202, 330), mux(177.5, 1013, 504, {num_chn: 0})]
const SCAN = {stage: 'done', channels_before: 38, channels_after: 38, weak: []}
const RECORD = {at: 1797849780, by: 'box', frequencies: [{frequency: 177500000, result: 'moved_here',
  quality: {rounds: 3, badRounds: 0, errors: 0, strength: 86}}]}
const LOG = ['FREETVBOXD CHANNEL SCAN FREQUENCY=177500000 LOCKED=1',
  'FREETVBOXD CHANNEL SCAN DROP FREQUENCY=177500000 RC=0']

const GUIDE_LOG = ['2026-12-29 16:01:33.252 [   INFO]:subscription: 0002: "epggrab" subscribing to mux "184.500 MHz"',
  '2026-12-29 16:01:35.252 [WARNING]:tbl-base: pat: 184.500 MHz: TSID zero value detected, ignoring']
const muxId = (mhz) => String(mhz * 1e6).padStart(32, '0')
const service = (frequency, name) => ({uuid: name, multiplex_uuid: muxId(frequency), svcname: name,
  channel: [`channel-${name}`]})
const SERVICES = [service(184.5, 'SBS ONE'), service(184.5, 'SBS Chill'),
  {...service(184.5, 'Data'), channel: []}, service(571.5, '7 Brisbane'), service(571.5, '7two')]
const GUIDE_MUXES = MUXES.map((each) => ({...each, epg: 101, epg_module_id: 'eit',
  eit_tsid_nocheck: false, uuid: muxId(Number(each.iptv_url.split('/').at(-1)) / 1e6)}))
const GUIDE_CUTS = ['FREETVBOXD PREEMPT TUNER=1 FREQUENCY=184500000 GUIDE_GRAB',
  'FREETVBOXD PREEMPT TUNER=2 FREQUENCY=571500000 GUIDE_GRAB_FOR_RECORDING']
const GUIDE_MARKS = [`${muxId(184.5)}:\t"complete": 1,`, `${muxId(571.5)}:\t"complete": 1,`,
  `${muxId(571.5)}:\t\t\t\t"${'b'.repeat(32)}"`, `${muxId(578.5)}:\t"complete": 0,`].join('\n')
const GUIDE_IDS = '     38 4e 03 01 32 02\n     62 50 03 01 32 02\n'

const boxWith = ({checks = 0, isTunerFree = true, isGuideRead = false} = {}) => {
  const asked = []
  let left = checks
  const answers = [
    ['-X POST', () => ''],
    ['/signal/groups', () => JSON.stringify({checking: asked.some((each) => each.includes('POST')) &&
      left-- > 0, tuner_free: isTunerFree, groups: GROUPS})],
    ['/mpegts/mux/grid', () => JSON.stringify({entries: isGuideRead ? GUIDE_MUXES : MUXES})],
    ['/mpegts/service/grid', () => isGuideRead ? JSON.stringify({entries: SERVICES}) : ''],
    ['/epg/events/grid', () => JSON.stringify({entries: [{channelUuid: 'channel-7 Brisbane'}]})],
    ['/stream/mux/', () => GUIDE_IDS],
    ['PREEMPT', () => `${GUIDE_CUTS.join('\n')}\n`],
    ['otamux', () => isGuideRead ? GUIDE_MARKS : ''],
    ['tvheadend.log', () => `${GUIDE_LOG.join('\n')}\n`],
    ['/channels/scan', () => JSON.stringify(SCAN)],
    ['channel-scan-last.json', () => JSON.stringify(RECORD)],
    ['grep', () => `${LOG.join('\n')}\n`],
  ]
  const run = async (command) => {
    asked.push(command)
    return {code: 0, output: answers.find(([part]) => command.includes(part))?.[1]() ?? ''}
  }
  return {asked, run}
}

const clock = () => {
  const time = {ms: 0}
  return {time, now: () => time.ms, pause: async (ms) => { time.ms += ms }}
}

const read = (shell, {now, pause} = clock()) => readSignalReport({shell, now, pause})

test('each frequency has its ids, its last scan, its strength and its errors', async () => {
  const {frequencies, lastScan, boxScan, installScan, log} = await read(boxWith())
  assert.deepEqual(frequencies.map(({frequency, onid, tsid, scanned, channels, strength,
    errorsLastHour}) => [frequency / 1e6, onid, tsid, scanned, channels, strength, errorsLastHour]),
  [[177.5, 1013, 504, true, 0, undefined, undefined], [184.5, 3202, 330, true, 8, 86, 0],
    [571.5, 1013, 504, true, 8, 56, 5000], [578.5, 3202, 330, false, 8, 55, 3486]])
  assert.deepEqual(lastScan, SCAN)
  assert.deepEqual([boxScan, installScan], [RECORD, null])
  assert.deepEqual(log, LOG)
})

test('the report holds nothing private, and the masks leave it as it is', async () => {
  const report = await read(boxWith())
  assert.deepEqual(redactSecrets(report), report)
  assert.ok(!JSON.stringify(report).includes('a'.repeat(32)))
})

test('a check that never ends holds the report for 16 seconds at most', async () => {
  const time = clock()
  const {frequencies} = await read(boxWith({checks: 1000}), time)
  assert.equal(time.time.ms, 16000)
  assert.equal(frequencies.length, 4)
})

test('a box that hangs on every command holds the report for 30 seconds at most', async () => {
  const time = clock()
  const shell = boxWith({checks: 1000})
  const slow = {run: async (command, {timeoutMs}) => {
    time.time.ms += timeoutMs
    return shell.run(command)
  }}
  await read(slow, time)
  assert.ok(time.time.ms <= 30000, `${time.time.ms} ms`)
})

test('with no free tuner, no check starts and the readings so far are used', async () => {
  const shell = boxWith({isTunerFree: false})
  const {frequencies} = await read(shell)
  assert.ok(shell.asked.every((command) => !command.includes('POST')))
  assert.equal(frequencies.at(-1).errorsLastHour, 3486)
})

test('a box in Service Mode, or a closed shell, gives an empty list at once', async () => {
  const shell = {run: async () => { throw new Error('closed') }}
  const time = clock()
  assert.deepEqual(await read(shell, time), {frequencies: [], lastScan: null, boxScan: null,
    installScan: null, log: [], guideLog: [], guideCuts: []})
  assert.equal(time.time.ms, 0)
})

test('each frequency shows which channels have a guide and how the recorder reads it', async () => {
  const {frequencies, guideLog} = await read(boxWith({isGuideRead: true}))
  const facts = Object.fromEntries(frequencies.map((each) => [each.frequency / 1e6, each]))
  assert.deepEqual([facts[184.5].epg, facts[184.5].epg_module_id, facts[184.5].eit_tsid_nocheck],
    [101, 'eit', false])
  assert.equal(facts[184.5].channelsWithGuide, 0)
  assert.deepEqual(facts[184.5].channelsWithoutGuide, ['SBS ONE', 'SBS Chill'])
  assert.equal(facts[571.5].channelsWithGuide, 1)
  assert.deepEqual(facts[571.5].channelsWithoutGuide, ['7two'])
  assert.deepEqual(guideLog, GUIDE_LOG)
})

test('guide reads that lost their tuner have their own lines, beside the lines of the scan', async () => {
  const {log, guideCuts} = await read(boxWith())
  assert.deepEqual([log, guideCuts], [LOG, GUIDE_CUTS])
})

test('no command needs more than the plain patterns of the factory shell', async () => {
  const shell = boxWith({isGuideRead: true})
  await read(shell)
  assert.deepEqual(shell.asked.filter((command) => /\{\d+\}|\[\[:/.test(command)), [])
})

test('each frequency shows the mark of the recorder and its last guide read', async () => {
  const {frequencies} = await read(boxWith({isGuideRead: true}))
  assert.deepEqual(frequencies.map(({frequency, guideReadDone, guideServices, lastGuideRead}) =>
    [frequency / 1e6, guideReadDone, guideServices, lastGuideRead]), [
    [177.5, null, 0, null], [184.5, true, 0, '2026-12-29 16:01:33'], [571.5, true, 1, null],
    [578.5, false, 0, null]])
})

test('a frequency with no guide at all shows the ids inside its guide data', async () => {
  const shell = boxWith({isGuideRead: true})
  const {frequencies} = await read(shell)
  const withIds = frequencies.filter(({idsInGuideData}) => idsInGuideData)
  assert.deepEqual(withIds.map(({frequency, idsInGuideData}) => [frequency / 1e6, idsInGuideData]),
    [[184.5, [{table: 0x4e, sections: 38, onid: 0x3202, tsid: 0x301},
      {table: 0x50, sections: 62, onid: 0x3202, tsid: 0x301}]]])
  assert.equal(shell.asked.filter((command) => command.includes('/stream/mux/')).length, 1)
})

test('with no free tuner the guide data of a frequency is not read', async () => {
  const shell = boxWith({isGuideRead: true, isTunerFree: false})
  await read(shell)
  assert.ok(shell.asked.every((command) => !command.includes('/stream/mux/')))
})
