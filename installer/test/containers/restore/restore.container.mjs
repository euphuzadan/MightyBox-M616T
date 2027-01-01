import '../only-in-container.mjs'
import {test, after} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync, spawn} from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import os from 'node:os'
import path from 'node:path'
import * as tvh from '../../../src/tvheadend.js'
import {makeBox, requestOk, boot, assertUninstalled, at, read, write, hostShell, reinstall,
  treeHashes, CHANNEL_LIST, TVHEADEND} from '../../uninstall-fixtures.js'
import {channelIndex} from '../../../src/fetch-channels.js'
import {keptContents, parseKeptSettings} from '../../../src/kept-settings.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-home-'))
const {findKeptSets, listKeptSets, restoreKeptSet, saveComputerCopy} = await import('../../../src/kept.js')
const {missingItems} = await import('../../../src/not-restored.js')
const {bringAcross} = await import('../../../src/bring-across.js')

const MAC = '02:00:00:00:00:01'
const DATA = 'tmp/sda1/freetvbox'
const MUXES = {177500000: [['Hill TV', 7], ['Hill TV', 70], ['Hill "Two" é', 72]],
  226500000: [['Bay TV', 2], ['Bay News', 24]]}
const FUTURE = Math.floor(Date.now() / 1000) + 86400
const client = tvh.createClient({url: 'http://127.0.0.1:9981'})
const state = {recorder: null, isTunerOn: false}

test('a real recorder: everything comes back, and a video with no entry comes back under its file name', async () => {
  const {box} = await prepared()
  const before = await scannedChannels(box)
  await assertTrueShape(box, before)
  await setUpPerson({box, channels: before})
  const whileRunning = keptChannels(box)
  write(box.root, CHANNEL_LIST, listOf(before))
  await wait(3000)
  await stopRecorder('SIGKILL')
  assert.deepEqual(keptChannels(box), whileRunning)
  assert.deepEqual(whileRunning, before.map(labelOf).sort())
  await uninstallAndInstall(box)

  const now = await scannedChannels(box)
  assert.ok(now.every(({uuid}) => !before.some((old) => old.uuid === uuid)))
  const shell = hostShell(box)
  const result = await restoreNewest({shell})
  assert.equal(result.brought, true, result.reason)
  assert.deepEqual(missingItems(result.missing).map(({text}) => text),
    ['Titles of these recordings, so the file name shows: Mine.'])
  assert.equal(box.sh(['restore-settings']).status, 0)
  await assertRestored({box, channels: now})
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
  await stopRecorder('SIGKILL')
})

test('a channel gone, a killed installer and changes on the TV: the second restore adds only the rest',
  async () => {
    const {box} = await prepared()
    const before = await scannedChannels(box)
    await setUpPerson({box, channels: before})
    await uninstallAndInstall(box)
    const channels = await scannedChannels(box)
    const gone = channels.find(({number}) => number === 24)
    await client.call('idnode/delete', {uuid: gone.uuid})
    const offer = (stage) => restoreNewest({shell: dyingAt({shell: hostShell(box), stage})})
    for (const stage of ['entries-done', 'kept-restored']) {
      assert.equal((await offer(stage)).failed, true, stage)
    }
    const {missing} = await offer()
    assert.deepEqual([missing.series, missing.stopped, missing.favourites],
      [['Late News'], ['an episode on Bay News'], []])
    assert.equal(box.sh(['restore-settings']).status, 0)
    assert.deepEqual((await grid('dvr/autorec/grid')).map(({name}) => name).sort(),
      ['Garden Hour', 'Harbour Patrol'])
    const upcoming = await grid('dvr/entry/grid_upcoming')
    assert.equal(upcoming.length, 1)

    const [garden] = (await grid('dvr/autorec/grid')).filter(({name}) => name === 'Garden Hour')
    await client.call('idnode/delete', {uuid: garden.uuid})
    await client.call('idnode/delete', {uuid: upcoming[0].uuid})
    write(box.root, `${DATA}/favourites.txt`, `${channels[0].uuid}\t1\tMine\n`)
    write(box.root, `${DATA}/remote-buttons`, 'netflix=games\n')
    await tvh.mapChannels({client})
    assert.equal((await offer('forget')).failed, true)
    assert.equal((await offer()).brought, false)
    assert.equal(box.sh(['restore-settings']).status, 0)
    assert.deepEqual((await grid('dvr/autorec/grid')).map(({name}) => name).sort(),
      ['Harbour Patrol', 'Late News'])
    assert.equal((await grid('dvr/entry/grid_upcoming')).length, 0)
    assert.equal(read(box, `${DATA}/favourites.txt`), `${channels[0].uuid}\t1\tMine\n`)
    assert.equal(read(box, `${DATA}/remote-buttons`), 'netflix=games\n')
    assert.match(read(box, `${DATA}/stopped-episodes.txt`), /example\.test\/1/)
    assert.deepEqual(await findKeptSets({shell: hostShell(box), mac: MAC}), [])
  })

test('each source, with and without each kind of recording, on a real recorder', async () => {
  const {box} = await prepared()
  const before = await scannedChannels(box)
  await setUpPerson({box, channels: before})
  await uninstallAndInstall(box)
  write(box.root, 'tmp/sda1/PVR/record54.mpg', 'fetch video 54')
  await scannedChannels(box)
  await wait(5000)
  await stopRecorder('SIGKILL')
  const saved = fs.mkdtempSync(path.join(os.tmpdir(), 'sources-'))
  fs.cpSync(box.root, saved, {recursive: true, verbatimSymlinks: true})
  const conf = read(box, `${DATA}/settings.conf`)
  for (const source of ['last-install', 'file', 'fresh', 'fetch']) {
    for (const keeps of [true, false]) {
      for (const fetches of [true, false]) {
        fs.rmSync(box.root, {recursive: true, force: true})
        fs.cpSync(saved, box.root, {recursive: true, verbatimSymlinks: true})
        await startRecorder(box)
        const shell = hostShell(box)
        const [{id}] = await listKeptSets({shell, mac: null})
        await bringAcross({shell, client, mac: null, ui: quietUi, readPlan: async () => ({...FETCH_PLAN, currentSettings: conf}),
          chosen: {backup: {name: 'a.json', backup: BACKUP},
            sources: {lastInstall: {recordings: 1, hasSettings: true,
              sets: [{id, recordings: 1, hasSettings: true}]}},
            answers: {source, 'restore-recordings': keeps, 'import-recordings': fetches,
              ...(source === 'fetch' && {'import-settings': true})}}})
        box.sh(['restore-settings'])
        const name = `${source}, ${keeps}, ${fetches}`
        const rules = (await grid('dvr/autorec/grid')).map((rule) => rule.name).sort()
        assert.deepEqual(rules, source === 'last-install'
          ? ['Garden Hour', 'Harbour Patrol', 'Late News'] : source === 'file' ? ['From the file'] : [], name)
        const entries = [...await grid('dvr/entry/grid_finished'), ...await grid('dvr/entry/grid_failed')]
        const files = entries.map(({filename}) => path.basename(filename)).sort()
        assert.deepEqual(files, [fetches && 'Fetch show.ts', keeps && 'Mine.ts'].filter(Boolean),
          `${name} ${JSON.stringify(entries.map(({filename, status, sched_status: at}) => [filename, status, at]))}`)
        assert.equal(fs.existsSync(at(box, 'tmp/sda1/PVR/record54.mpg')), !fetches, name)
        const now = read(box, `${DATA}/settings.conf`)
        if (source === 'fresh') assert.equal(now, conf, name)
        if (source === 'file') assert.equal(now, `${conf}zoom=3\n`, name)
        if (source === 'fetch') assert.equal(now, `${conf}subtitles=0\n`, name)
        const sets = (await listKeptSets({shell, mac: null}))
          .map(({recordings, hasSettings}) => [recordings, hasSettings])
        assert.deepEqual(sets, keeps && source === 'last-install' ? []
          : [[keeps ? 0 : 1, source !== 'last-install']], name)
        await stopRecorder('SIGKILL')
      }
    }
  }
  fs.rmSync(saved, {recursive: true})
})

const FETCH_PLAN = {source: 'websql', relink: [], series: [], favourites: [], existingFavourites: [],
  recordings: [{record: 'record54', diskId: '540623765', title: 'Fetch show', bytes: 14,
    start: 1771459200, stop: 1771462800, fileName: 'Fetch show.ts', channel: 'Bay TV'}],
  context: {index: channelIndex({channels: [], services: []}), guideTitles: new Map(), uriPrefixes: new Map()},
  settings: [{key: 'subtitles', value: 0, action: 'add'}], parental: null}

const BACKUP = {settings: {zoom: '3'}, favourites: [], hidden_channels: [], priority: [],
  series_left_out: [], series: [{id: 'c'.repeat(32), rule: {name: 'From the file',
    title: '^From the file( ?[-:(].*)?$', enabled: true}}]}

test('a recorder killed straight after everything came back still has it all', async () => {
  const {box} = await prepared()
  const before = await scannedChannels(box)
  await setUpPerson({box, channels: before})
  await uninstallAndInstall(box)
  await scannedChannels(box)
  await wait(5000)
  assert.equal((await restoreNewest({shell: hostShell(box)})).brought, true)
  await stopRecorder('SIGKILL')
  assert.deepEqual(await findKeptSets({shell: hostShell(box), mac: MAC}), [])
  await startRecorder(box)
  assert.deepEqual((await grid('dvr/autorec/grid')).map(({name}) => name).sort(),
    ['Garden Hour', 'Harbour Patrol', 'Late News'])
  assert.equal((await grid('dvr/entry/grid_upcoming')).length, 1)
  const entries = [...await grid('dvr/entry/grid_finished'), ...await grid('dvr/entry/grid_failed')]
  assert.deepEqual(entries.map(({filename}) => path.basename(filename)), ['Mine.ts'])
  await stopRecorder('SIGKILL')
})

test('a disk that fills during the export stops the uninstall with everything in place', () => {
  const tmpdir = process.env.TMPDIR
  process.env.TMPDIR = '/small'
  const box = makeBox()
  process.env.TMPDIR = tmpdir
  if (!tmpdir) delete process.env.TMPDIR
  write(box.root, `${DATA}/favourites.txt`, 'some-channel\t1\tExample TV\n'.repeat(15000))
  const before = treeHashes(box.root, ['tools'])
  execFileSync('sh', ['-c', 'dd if=/dev/zero of=/small/filler bs=1024 2> /dev/null || true'])
  fs.truncateSync('/small/filler', fs.statSync('/small/filler').size - LEFT_FREE)
  const refused = box.sh(['request', 'a'])
  assert.equal(refused.status, 5, refused.stdout)
  assert.match(refused.stdout, /^REFUSED The settings to keep couldn't be written/m)
  assert.equal(box.sh(['status']).stdout.trim(), 'requested none')
  fs.rmSync('/small/filler')
  assert.deepEqual(treeHashes(box.root, ['tools']), before)
  requestOk(box, 'a')
})

test('a disk that fills before the restart keeps the waiting and the newer favourites', () => {
  const tmpdir = process.env.TMPDIR
  process.env.TMPDIR = '/small'
  const box = makeBox()
  process.env.TMPDIR = tmpdir
  if (!tmpdir) delete process.env.TMPDIR
  const files = {[`${DATA}/.kept-restore/favourites.txt`]: 'a\t1\tOne\n',
    [`${DATA}/.kept-restore/reminders.txt`]: '5\t6\t1\t0\ta\tOne\tShow\n',
    [`${DATA}/favourites.txt`]: 'mine\t3\tMine\n', [`${DATA}/reminders.txt`]: '7\t8\t3\t0\tmine\tMine\tMy show\n'}
  for (const [name, text] of Object.entries(files)) write(box.root, name, text)
  for (const name of Object.keys(files).slice(0, 2)) fs.utimesSync(at(box, name), 1, 1)
  write(box.root, `${DATA}/.kept-restore/ready`, 'ready\n')
  execFileSync('sh', ['-c', 'dd if=/dev/zero of=/small/filler bs=1024 2> /dev/null || true'])
  assert.equal(box.sh(['restore-settings']).status, 1)
  for (const [name, text] of Object.entries(files)) assert.equal(read(box, name), text, name)
  fs.rmSync('/small/filler')
  assert.equal(box.sh(['restore-settings']).status, 0)
  assert.equal(read(box, `${DATA}/favourites.txt`), 'mine\t3\tMine\na\t1\tOne\n')
  assert.match(read(box, `${DATA}/reminders.txt`), /My show\n.*Show\n$/)
})

const LEFT_FREE = 200 * 1024

const prepared = async () => {
  await stopRecorder('SIGKILL')
  fs.rmSync(process.env.FREETVBOX_HOME, {recursive: true, force: true})
  fs.mkdirSync(process.env.FREETVBOX_HOME)
  if (!state.isTunerOn) {
    makeStreams()
    await startTuner()
    state.isTunerOn = true
  }
  const box = makeBox()
  delete box.environment.UNINSTALL_CHANNELS_FILE
  fs.rmSync(at(box, TVHEADEND), {recursive: true, force: true})
  fs.rmSync(at(box, CHANNEL_LIST))
  fs.rmSync('/recordings', {force: true})
  fs.symlinkSync(at(box, `${DATA}/alpine/recordings`), '/recordings')
  return {box}
}

const listOf = (channels) => channels.map(({uuid, number, name}) =>
  `${uuid}\t${number}\t${name}\n`).join('')

const uninstallAndInstall = async (box) => {
  if (state.recorder.signalCode === null) await wait(5000)
  const {stdout} = box.sh(['export', '-'])
  const id = /^plan_id=(\d+)$/m.exec(requestOk(box, 'a').stdout)[1]
  await stopRecorder('SIGKILL')
  assert.equal(boot(box).status, 0)
  assertUninstalled(box, {runlevel: '1'})
  await saveComputerCopy({mac: MAC, id, text: stdout})
  reinstall(box)
}

const restoreNewest = async ({shell}) => {
  const [newest] = await findKeptSets({shell, mac: MAC})
  return newest ? restoreKeptSet({shell, client, mac: MAC, ui: quietUi, id: newest.id}) : {brought: false}
}

const dyingAt = ({shell, stage}) => ({...shell, run: (command, options) => {
  if (stage && command.includes(stage) && !command.startsWith('cat ')) throw new Error('killed')
  return shell.run(command, options)
}})

after(async () => {
  await stopRecorder('SIGKILL')
  setImmediate(() => process.exit())
})

const scannedChannels = async (box) => {
  await startRecorder(box)
  const network = await tvh.ensureNetwork({client, freetvboxdUrl: 'http://127.0.0.1:9990',
    tunings: Object.keys(MUXES).map((frequency) => ({frequency: Number(frequency), bandwidth: 7}))})
  await tvh.scanUntilDone({client, networkUuid: network.uuid, pollMs: 1000})
  await tvh.mapChannels({client})
  const channels = await grid('channel/grid')
  assert.deepEqual(channels.map(labelOf).sort(), Object.values(MUXES).flat()
    .map(([name, number]) => `${number} ${name}`).sort())
  return channels
}

const assertTrueShape = async (box, channels) => {
  for (const {uuid} of channels) {
    const conf = JSON.parse(read(box, `${TVHEADEND}/channel/config/${uuid}`))
    assert.ok(!conf.name && !conf.number && conf.services.length === 1, JSON.stringify(conf))
  }
}

const labelOf = ({number, name}) => `${number} ${name}`

const keptChannels = (box) => [...keptContents(parseKeptSettings(box.sh(['export', '-']).stdout))
  .channels.values()].map(labelOf).sort()

const setUpPerson = async ({box, channels}) => {
  const by = (number) => channels.find((channel) => channel.number === number)
  const [config] = await grid('dvr/config/grid')
  for (const [name, number] of [['Harbour Patrol', 70], ['Garden Hour', 7], ['Late News', 24]]) {
    await client.call('dvr/autorec/create', {conf: {enabled: true, name, channel: by(number).uuid,
      title: `^${name}( ?[-:(].*)?$`, start_extra: 2, stop_extra: 10, config_name: config.uuid,
      weekdays: [1, 2, 3, 4, 5, 6, 7]}})
  }
  await client.call('dvr/entry/create', {conf: {channel: by(72).uuid, start: FUTURE,
    stop: FUTURE + 1800, title: {eng: 'One-off film'}, config_name: config.uuid}})
  const rules = await grid('dvr/autorec/grid')
  const line = (number) => `${by(number).uuid}\t${number}\t${by(number).name}\n`
  const data = {
    'favourites.txt': line(70) + line(2) + line(72),
    'hidden-channels.txt': line(24),
    'reminders.txt': `${FUTURE}\t${FUTURE + 1800}\t2\t9\t${by(2).uuid}\tBay TV\tTide report\n`,
    'remote-buttons': `netflix=channel ${by(7).uuid}\napps=guide\n`,
    'stopped-episodes.txt': `old-entry ${by(24).uuid} ${FUTURE} example.test/1\n`,
    'recording-priority.txt': ['Late News', 'one-offs', 'Harbour Patrol', 'Garden Hour']
      .map((name) => `${rules.find((rule) => rule.name === name)?.uuid ?? name}\n`).join(''),
  }
  for (const [name, text] of Object.entries(data)) write(box.root, `${DATA}/${name}`, text)
}

const assertRestored = async ({box, channels}) => {
  const label = (uuid) => labelOf(channels.find((channel) => channel.uuid === uuid) ?? {})
  const lines = (name) => read(box, `${DATA}/${name}`).trim().split('\n')
  const rules = await grid('dvr/autorec/grid')
  assert.deepEqual(rules.map(({name, channel, start_extra: early}) => [name, label(channel), early]).sort(),
    [['Garden Hour', '7 Hill TV', 2], ['Harbour Patrol', '70 Hill TV', 2], ['Late News', '24 Bay News', 2]])
  const upcoming = await grid('dvr/entry/grid_upcoming')
  assert.deepEqual(upcoming.map(({channel, disp_title: title}) => [label(channel), title]),
    [['72 Hill "Two" é', 'One-off film']])
  assert.deepEqual(lines('favourites.txt').map((line) => label(line.split('\t')[0])),
    ['70 Hill TV', '2 Bay TV', '72 Hill "Two" é'])
  assert.deepEqual(lines('hidden-channels.txt').map((line) => line.split('\t').slice(1)),
    [['24', 'Bay News']])
  assert.deepEqual(lines('reminders.txt').map((line) => line.split('\t'))
    .map(([, , , , uuid, , title]) => [label(uuid), title]), [['2 Bay TV', 'Tide report']])
  assert.deepEqual(lines('remote-buttons').map((line) =>
    line.replace(/channel (\S+)/, (_, uuid) => label(uuid))), ['netflix=7 Hill TV', 'apps=guide'])
  assert.equal(label(lines('stopped-episodes.txt')[0].split(' ')[1]), '24 Bay News')
  assert.deepEqual(lines('recording-priority.txt').map((line) =>
    rules.find(({uuid}) => uuid === line)?.name ?? line),
  ['Late News', 'one-offs', 'Harbour Patrol', 'Garden Hour'])
}

const startRecorder = async (box) => {
  const folder = at(box, TVHEADEND)
  fs.mkdirSync(folder, {recursive: true})
  state.recorder = spawn('tvheadend', ['-u', 'root', '-g', 'root', '-c', folder, '--noacl',
    '--http_port', '9981'], {stdio: 'ignore'})
  await tvh.waitForTvheadend({client})
}

const stopRecorder = (signal) => new Promise((resolve) => {
  const {recorder} = state
  if (!recorder || recorder.exitCode !== null || recorder.signalCode) return resolve()
  recorder.once('exit', resolve)
  recorder.kill(signal)
})

const makeStreams = () => {
  for (const [frequency, services] of Object.entries(MUXES)) {
    const inputs = services.flatMap(() =>
      ['-f', 'lavfi', '-i', 'testsrc=size=320x240:rate=25'])
    const maps = services.flatMap((_, index) => ['-map', `${index}:v`])
    const programs = services.flatMap(([title], index) =>
      ['-program', `title=${title}:program_num=${index + 1}:st=${index}`])
    execFileSync('ffmpeg', ['-v', 'error', ...inputs, ...maps, '-t', '20', '-c:v', 'mpeg2video',
      '-b:v', '200k', ...programs, '-mpegts_original_network_id', '4115',
      '-mpegts_transport_stream_id', String(Number(frequency) / 500000), '-mpegts_flags', '+nit',
      '-f', 'mpegts', `/tmp/${frequency}.ts`])
    addChannelNumbers({file: `/tmp/${frequency}.ts`, streamId: Number(frequency) / 500000,
      numbers: services.map(([, number]) => number)})
  }
}

const NETWORK_ID = 4115
const NETWORK_PID = 16
const PACKET = 188

const addChannelNumbers = ({file, streamId, numbers}) => {
  const bytes = fs.readFileSync(file)
  const section = Buffer.alloc(PACKET - 4, 0xff)
  Buffer.concat([Buffer.from([0]), networkSection({streamId, numbers})]).copy(section)
  for (let offset = 0; offset < bytes.length; offset += PACKET) {
    if ((bytes.readUInt16BE(offset + 1) & 0x1fff) === NETWORK_PID) section.copy(bytes, offset + 4)
  }
  fs.writeFileSync(file, bytes)
}

const networkSection = ({streamId, numbers}) => {
  const list = Buffer.from(numbers.flatMap((number, index) =>
    [0, index + 1, 0xfc | number >> 8, number & 0xff]))
  const descriptors = Buffer.concat([Buffer.from([0x83, list.length]), list])
  const stream = Buffer.concat([word(streamId), word(NETWORK_ID), word(0xf000 | descriptors.length),
    descriptors])
  const body = Buffer.concat([word(NETWORK_ID), Buffer.from([0xc1, 0, 0]), word(0xf000),
    word(0xf000 | stream.length), stream])
  const section = Buffer.concat([Buffer.from([0x40]), word(0xf000 | body.length + 4), body])
  const checksum = Buffer.alloc(4)
  checksum.writeUInt32BE(crcOf(section))
  return Buffer.concat([section, checksum])
}

const word = (value) => Buffer.from([value >> 8 & 0xff, value & 0xff])

const crcOf = (bytes) => bytes.reduce((crc, byte) => Array.from({length: 8}).reduce(
  (value) => (value & 0x80000000 ? value << 1 ^ 0x04c11db7 : value << 1), crc ^ byte << 24), -1) >>> 0

const startTuner = () => new Promise((resolve) => {
  http.createServer((request, response) => {
    const frequency = /\/mux\/(\d+)/.exec(request.url)?.[1]
    if (!MUXES[frequency]) return response.writeHead(503).end('No lock\n')
    response.writeHead(200, {'content-type': 'video/mp2t'})
    sendPaced({response, bytes: fs.readFileSync(`/tmp/${frequency}.ts`)})
  }).listen(9990, '127.0.0.1', resolve)
})

const sendPaced = ({response, bytes}) => {
  const chunk = 188 * 200
  let offset = 0
  const timer = setInterval(() => {
    response.write(bytes.subarray(offset, offset + chunk))
    offset = offset + chunk < bytes.length ? offset + chunk : 0
  }, 100)
  response.on('close', () => clearInterval(timer))
}

const grid = async (route) => (await client.call(`${route}?limit=1000`)).entries

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const quietUi = {title: () => {}, info: () => {}, warn: () => {}, line: () => {}, table: () => {},
  step: async (_label, action) => action(), confirm: async () => true, ask: async () => 'y'}
