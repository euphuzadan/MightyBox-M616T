import '../only-in-container.mjs'
import {test, before, beforeEach, afterEach} from 'node:test'
import assert from 'node:assert/strict'
import {execFile} from 'node:child_process'
import fs from 'node:fs'
import {promisify} from 'node:util'
import {DATA, HOME, MAC, ORIGINAL, box, buildRecorder, cutAndStart, followReboots, memconfig, powerOn,
  resetBox, setSignals} from './pretend-box.mjs'
import {makeStream} from '../../../../tvh-test/weak-scan/tools.mjs'

process.env.FREETVBOX_HOME = '/var/tmp/computer'
const {boxDirectory, loadBoxState, saveBoxState} = await import('../../../src/state.js')
const {ensureSshKey} = await import('../../../src/ssh-key.js')
const {openSshShell} = await import('../../../src/ssh.js')
const {install} = await import('../../../src/install.js')
const {planFetchImport} = await import('../../../src/fetch-import.js')
const {installedMemconfig} = await import('../../../src/memconfig.js')
const tvh = await import('../../../src/tvheadend.js')

const HOST = '127.0.0.1'
const FREETVBOX = installedMemconfig({original: ORIGINAL})
const KNOWN = {id: 'known', name: 'M616T'}
const [SEVEN, NINE, OTHER_SEVEN] = [177500000, 191500000, 557500000]
const VIDEO = '/rig/welcome.ts'
const client = tvh.createClient({url: `http://${HOST}:9981`})
const FROM_FETCH = {sources: {fetch: {recordings: 3}}, answers: {source: 'fetch', 'import-recordings': true}}
const has = (file) => fs.existsSync(file)
const grid = async (path) => (await client.call(`${path}?limit=500`)).entries
let stopFollowing = () => {}

const openBox = () => openSshShell({host: HOST, keyFile: `${boxDirectory(MAC)}/id_ed25519`})

const script = (text) => Buffer.from(`#!/bin/sh\n${text}\n`)

const payload = () => ({manifest: {built: 'now', version: '1.0.15', files: {}}, compat: {}, copy: {},
  welcome: {'welcome.ts': fs.readFileSync(VIDEO)},
  home: {'boot.sh': fs.readFileSync('/v/boot-hook/boot.sh'), 'update.sh': script('/pretend/reboot'),
    'uninstall.sh': fs.readFileSync('/v/boot-hook/uninstall.sh')},
  data: {'start-alpine.sh': script('echo ALPINE_STARTED'), freetvboxd: script('exit 0')}})

const look = async (firmware) => {
  const isInstalled = has(`${HOME}/boot.sh`)
  return {mac: MAC, installed: isInstalled, tuners: 4, firmware, hashes: {a: '1'}, phoenix: null,
    identity: {model: 'M616T', chips: ['brcm,bcm7439b0'], boltVersion: '1.29.2685', tuners: 4,
      factoryVersion: firmware ? '1.0.1832' : '1.0.9999'},
    dataExisted: isInstalled, homeExisted: isInstalled, legacyHome: false, legacyData: false,
    original: ORIGINAL, environment: {MEMCONFIG: memconfig()},
    storage: {ok: true, freeGb: 500, sizeGb: 900, oldRecordings: 0}}
}

const PRETEND_STEPS = {
  'Save the release source for updates': () => null,
  'Copy game art': () => null,
  'Set up voice search if the box has Bluetooth (downloads about 76 MB)': () => null,
  'Build Alpine Linux on the box (downloads about 58 MB)': async () => {
    if (!has(`${DATA}/alpine`)) buildRecorder()
    const {startRecorder} = await import('./pretend-box.mjs')
    startRecorder()
    return {isUpdated: true}
  },
}

const run = async ({firmware = KNOWN, answers = [], onStep = {}, options = {}, chosen = null}) => {
  const seen = {steps: [], pages: [], info: []}
  const say = (text) => {
    seen.info.push(text)
    if (process.env.VERBOSE) console.log(text)
  }
  const ui = {info: say, warn: say, title: say, note: say, line: () => {}, table: () => {},
    interactive: () => false, confirm: async () => true, chooseAfterStop: async () => null,
    chooseWithoutSignal: async (page) => {
      seen.pages.push(page)
      const answer = answers.shift()
      return typeof answer === 'function' ? answer() : answer
    },
    step: async (label, work) => {
      say(`… ${label}`)
      seen.steps.push(label)
      await onStep[label]?.()
      return (PRETEND_STEPS[label] ?? work)()
    }}
  const result = await install({host: HOST, mac: MAC, ui, connect: openBox, look: () => look(firmware),
    readPayload: async () => payload(),
    options: {chosen, region: 'au', skipInternetCheck: true, ...options}})
    .catch((error) => ({error}))
  return {...seen, ...result}
}

const startsFetch = async () => {
  await cutAndStart()
  assert.equal(memconfig(), ORIGINAL)
  await cutAndStart()
  assert.equal(box.system, 'fetch')
}

const startsWholeFreetvbox = async () => {
  await cutAndStart()
  assert.equal(memconfig(), FREETVBOX)
  await cutAndStart()
  assert.equal(box.system, 'freetvbox')
  await tvh.waitForTvheadend({client})
  assert.deepEqual((await grid('mpegts/network/grid')).map(({networkname}) => networkname), ['Freetvbox'])
  assert.equal(has(`${HOME}/pending`), false)
}

const savedTrial = () => JSON.parse(fs.readFileSync(`${boxDirectory(MAC)}/fingerprint.json`)).trialBoot
const acceptedFiles = async () => (await loadBoxState(MAC)).untestedFiles
const nothingLeftOfTheTrial = async () => {
  assert.deepEqual(await grid('dvr/entry/grid'), [])
  assert.deepEqual(fs.readdirSync('/recordings'), [])
}
const scanOnTheTv = async () => JSON.parse((await promisify(execFile)('/rig/driver', ['scan'],
  {timeout: 900000})).stdout.trim().split('\n').at(-1))
const aerialIn = () => setSignals([[SEVEN, 'seven'], [NINE, 'nine']])
const bothRegionsIn = () => setSignals([[SEVEN, 'seven'], [NINE, 'nine'], [OTHER_SEVEN, 'other-seven']])
const aerialOut = () => setSignals([])
const died = () => new Promise(() => {})

before(async () => {
  makeStream({name: 'seven', tsid: 1282, services: ['7', '7two'], lcns: [7, 72]})
  makeStream({name: 'other-seven', tsid: 1298, services: ['7', '7two'], ids: [21, 22], lcns: [7, 72]})
  makeStream({name: 'nine', tsid: 1056, services: ['9'], lcns: [9]})
  makeStream({name: 'welcome', tsid: 1, services: ['Welcome']})
})

beforeEach(async () => {
  fs.rmSync(process.env.FREETVBOX_HOME, {recursive: true, force: true})
  fs.rmSync('/pretend/recorder-built', {force: true})
  await saveBoxState({mac: MAC, state: {mac: MAC, rootPassword: 'secret-password', address: HOST}})
  box.publicKey = `${await ensureSshKey({mac: MAC})}.pub`
  await resetBox()
  aerialOut()
  stopFollowing = followReboots()
  await powerOn()
})

afterEach(() => stopFollowing())

test('known version: continue without TV gives a whole Freetvbox with an empty network', async () => {
  const {error, pages, isWithoutTv, waitsForImport, steps} = await run({answers: ['continue'], chosen: FROM_FETCH})
  assert.equal(error, undefined, error?.stack)
  assert.equal(pages.length, 1)
  assert.deepEqual([isWithoutTv, waitsForImport], [true, true])
  assert.ok(!steps.includes('Record a 30 second test'))
  assert.equal(has(`${DATA}/fetch-import.done`), false)
  assert.equal(has(`${DATA}/tvheadend-setup.done`), true)
  assert.equal(has(`${DATA}/installing`), false)
  await startsWholeFreetvbox()
  const shell = await openBox()
  await assert.rejects(planFetchImport({shell, client}), {code: 'no-channels'})
  aerialIn()
  const scan = await scanOnTheTv()
  assert.deepEqual([scan.stage, scan.channels_after], ['done', 3])
  assert.equal((await planFetchImport({shell, client})).source, 'none')
  shell.close()
})

test('known version: try again finds the channels when the aerial is in', async () => {
  const {error, summary, isWithoutTv} = await run({options: {skipRebootTest: true},
    answers: [() => { aerialIn(); return 'again' }]})
  assert.equal(error, undefined, error?.stack)
  assert.deepEqual([summary.channels, isWithoutTv], [3, false])
  assert.ok(summary.recording.bytes > 0)
})

test('known version: a signal with no TV data asks too, and leaves no frequency behind', async () => {
  setSignals([[SEVEN, 'silent']])
  const {error, pages} = await run({answers: ['continue'], options: {skipRebootTest: true}})
  assert.equal(error, undefined, error?.stack)
  assert.equal(pages.length, 1)
  assert.deepEqual(await grid('mpegts/mux/grid'), [])
})

test('known version: a closed page at the question leaves a whole Freetvbox', async () => {
  const {error, pages} = await run({answers: [null]})
  assert.equal(error.code, 'no-signal')
  assert.equal(pages[0].backLabel, null)
  assert.equal(has(`${DATA}/tvheadend-setup.done`), true)
  await startsWholeFreetvbox()
})

test('known version: a power cut at the question leaves a whole Freetvbox', async () => {
  const {error} = await run({answers: [async () => { await cutAndStart(); fs.rmSync('/tmp/.freetvbox-boot-committed'); return 'continue' }]})
  assert.ok(error)
  await startsWholeFreetvbox()
})

test('known version: a computer that goes away at the question leaves a whole Freetvbox', async () => {
  let asked
  const isAsked = new Promise((resolve) => { asked = resolve })
  run({answers: [() => { asked(); return died() }]})
  await isAsked
  await startsWholeFreetvbox()
})

test('known version: a power cut before the boot settings are confirmed starts Fetch', async () => {
  run({onStep: {'Confirm the boot settings once SSH works': died}})
  await waitFor(() => has('/var/lib/tvheadend/input/iptv/networks'))
  await startsFetch()
})

test('unknown version: continue without TV plays the video, keeps Freetvbox, and accepts nothing', async () => {
  const {error, needsTvTest, pages} = await run({firmware: null, answers: ['continue'], chosen: FROM_FETCH})
  assert.equal(error, undefined, error?.stack)
  assert.match(pages[0].untested, /tested/)
  assert.equal(needsTvTest, true)
  assert.equal(box.watched[0].bytes, fs.statSync(VIDEO).size)
  assert.equal(savedTrial().result, 'passed-without-tv')
  assert.equal(await acceptedFiles(), undefined)
  await nothingLeftOfTheTrial()
  await startsWholeFreetvbox()
  aerialIn()
  assert.equal((await scanOnTheTv()).channels_after, 3)
  const again = await run({firmware: null, options: {skipRebootTest: true}})
  assert.equal(again.error, undefined, again.error?.stack)
  assert.ok(again.steps.includes('Try live TV, a channel change and the test recording'))
  assert.equal(savedTrial().result, 'passed')
  assert.deepEqual(await acceptedFiles(), {a: '1'})
})

for (const [what, answer] of [['Go back to Fetch', 'stop'], ['a closed page', null]]) {
  test(`unknown version: ${what} at the question puts Fetch back and removes the files`, async () => {
    const {error} = await run({firmware: null, answers: [answer]})
    assert.equal(error.code, 'trial-reverted')
    assert.match(error.message, /No TV signal/)
    assert.deepEqual([has(DATA), has(HOME)], [false, false])
    await waitFor(() => box.system === 'fetch')
    assert.equal(memconfig(), ORIGINAL)
  })
}

test('unknown version: a power cut at the question starts Fetch', async () => {
  let asked
  const isAsked = new Promise((resolve) => { asked = resolve })
  run({firmware: null, answers: [() => { asked(); return died() }]})
  await isAsked
  await startsFetch()
})

test('unknown version: a power cut while the video plays starts Fetch', async () => {
  let playing
  const isPlaying = new Promise((resolve) => { playing = resolve })
  run({firmware: null, answers: ['continue'], onStep: {'Play a test video': () => { playing(); return died() }}})
  await isPlaying
  await startsFetch()
})

test('unknown version: a video with no picture and no sound puts Fetch back', async () => {
  box.player = 'broken'
  const {error} = await run({firmware: null, answers: ['continue']})
  assert.equal(error.code, 'trial-reverted')
  assert.equal(savedTrial().result, 'failed')
  await waitFor(() => box.system === 'fetch')
  assert.equal(memconfig(), ORIGINAL)
  assert.deepEqual(fs.readdirSync('/recordings'), [])
})

test('a repair with no signal keeps every channel, and a trial that fails keeps Freetvbox', async () => {
  aerialIn()
  const first = await run({options: {skipRebootTest: true, skipRecordingTest: true}})
  assert.equal(first.error, undefined, first.error?.stack)
  const before = await channels()
  assert.equal(before.length, 3)
  aerialOut()
  const known = await run({answers: ['continue'], options: {skipRebootTest: true}})
  assert.equal(known.error, undefined, known.error?.stack)
  assert.equal(known.pages[0].continueLabel, 'Continue without a signal')
  assert.equal(known.isWithoutTv, false)
  assert.deepEqual(await channels(), before)
  const unknown = await run({firmware: null, answers: [null]})
  assert.equal(unknown.error.code, 'no-signal')
  assert.equal(memconfig(), FREETVBOX)
  aerialIn()
  box.player = 'broken'
  const failed = await run({firmware: null, options: {skipRebootTest: true}})
  assert.equal(failed.error, undefined, failed.error?.stack)
  assert.equal(savedTrial().result, 'failed')
  assert.equal(await acceptedFiles(), undefined)
  setSignals([[SEVEN, 'silent']])
  await run({firmware: null, answers: [null]})
  assert.deepEqual(await channels(), before)
  await startsWholeFreetvbox()
})

for (const answer of ['works', 404, 409, 500, 'silent']) {
  test(`known version: an install adds each channel once when the box answers ${answer}`, async () => {
    bothRegionsIn()
    box.tidy = answer
    const {error, summary} = await run({options: {skipRebootTest: true, skipRecordingTest: true}})
    assert.equal(error, undefined, error?.stack)
    assert.equal(summary.channels, 5)
    assert.deepEqual(box.tidied[0].map(({frequency, strength}) => [frequency, strength]).sort(),
      [[SEVEN, 94], [NINE, 94], [OTHER_SEVEN, 94]].sort())
    if (answer === 'works') assert.deepEqual(await numbers(), [7, 9, 72, 350, 351])
    const scan = await scanOnTheTv()
    assert.equal(scan.stage, 'done', scan.problem)
    assert.deepEqual(await numbers(), [7, 9, 72, 350, 351])
  })
}

test('known version: a second install keeps a deleted channel away', async () => {
  aerialIn()
  const options = {skipRebootTest: true, skipRecordingTest: true}
  assert.equal((await run({options})).error, undefined)
  const deleted = (await grid('channel/grid')).find(({name}) => name === '7two')
  await client.call('idnode/delete', {uuid: deleted.uuid})
  assert.equal((await run({options})).error, undefined)
  assert.deepEqual(await numbers(), [7, 9])
})

const numbers = async () => (await grid('channel/grid')).map(({number}) => number).sort((a, b) => a - b)

const channels = async () => (await grid('channel/grid')).map(({uuid, name}) => [uuid, name]).sort()

const waitFor = async (isDone, seconds = 60) => {
  for (let at = 0; at < seconds * 5; at++) {
    if (await isDone()) return
    await new Promise((resolve) => setTimeout(resolve, 200))
  }
  assert.fail(`waited ${seconds} s`)
}
