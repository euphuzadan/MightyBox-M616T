import {test, after} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

const home = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-no-signal-'))
process.env.FREETVBOX_HOME = home
const {isNoSignal, noSignal, searchUntilAnswered} = await import('../src/no-signal.js')
const {noSignalPage, signalPageText} = await import('../src/no-signal-words.js')
const {finishSteps} = await import('../src/guide.js')
const {inTheTerminal, withoutTvLines} = await import('../src/scan-words.js')
const {isWaitingForChannels, waitingImport} = await import('../src/waiting-import.js')
const {playTrialVideo} = await import('../src/welcome-trial.js')
const {tryVideo, videoProblem, didTvWork} = await import('../src/trial-tv.js')
const {failTrial, runsFreetvbox, stopWithoutSignal, trialResultOf} =
  await import('../src/install.js')
const {boxDirectory, loadBoxState, saveBoxState} = await import('../src/state.js')
const {saveTrialResult} = await import('../src/compat-check.js')
const {installedMemconfig} = await import('../src/memconfig.js')
const {createUi, StepError} = await import('../src/ui.js')
const {withStepNames} = await import('../src/step-names.js')
const {planFetchImport} = await import('../src/fetch-import.js')
const {readBoxFacts} = await import('../src/box-facts.js')
const {ensureNetwork} = await import('../src/tvheadend.js')
const {BRING_IN_PHASE, RECORDING_PHASE, SCAN_PHASE, installPlan, phaseOfLabel, stepLine} = await import('../src/phases.js')

after(() => fs.rmSync(home, {recursive: true, force: true}))

const MAC = '02:00:00:00:00:78'
const ORIGINAL = 'vmalloc=380m bmem=768m@1279m'
const FREETVBOX = installedMemconfig({original: ORIGINAL})
const ID = 'a'.repeat(32)
const none = async () => { throw new StepError({label: 'Find TV channels', cause: noSignal()}) }

const asked = async ({searches, answers, ui, ...rest}) => {
  const events = []
  const result = await searchUntilAnswered({
    ui: ui ?? {chooseWithoutSignal: async (page) => { events.push(page); return answers.shift() }},
    search: () => searches.shift()(), page: () => 'page',
    prepare: async () => events.push('prepare'), resume: async () => events.push('resume'), ...rest,
  }).catch((error) => error)
  return {events, result}
}

test('a search that finds channels asks nothing', async () => {
  const {events, result} = await asked({searches: [async () => 'found'], answers: []})
  assert.deepEqual([events, result], [[], 'found'])
})

test('try again searches again, and the set-up is finished before each question', async () => {
  const {events, result} = await asked({searches: [none, none, async () => 'found'], answers: ['again', 'again']})
  assert.equal(result, 'found')
  assert.deepEqual(events, ['prepare', 'page', 'resume', 'prepare', 'page', 'resume'])
})

test('only the answer Continue goes on without a signal', async () => {
  assert.equal((await asked({searches: [none], answers: ['continue']})).result, null)
  for (const answer of ['stop', null, undefined, true, false]) {
    assert.equal(isNoSignal((await asked({searches: [none], answers: [answer]})).result), true, String(answer))
  }
})

test('--yes and a run with no terminal never go on without TV by themselves', async () => {
  for (const ui of [createUi({quiet: true, assumeYes: true}), {}]) {
    const {result} = await asked({ui, searches: [none], page: () => noSignalPage({channels: 0})})
    assert.equal(isNoSignal(result), true)
  }
})

const HAS_CHANNELS = {withoutTv: true, hasChannels: async () => true}

test('an install without TV never looks for a signal, also with an aerial in the box, and finishes the set-up', async () => {
  const prepared = []
  const {events, result} = await asked({searches: [() => assert.fail('it looked for a signal')], answers: [],
    withoutTv: true, prepare: async (facts) => prepared.push(facts)})
  assert.deepEqual([events, result, prepared], [[], null, [{isSkipped: true}]])
})

test('on a box that has channels, --without-tv answers only a search that found nothing', async () => {
  const {events, result} = await asked({searches: [none], answers: [], ...HAS_CHANNELS})
  assert.deepEqual([events, result], [['prepare'], null])
  assert.equal((await asked({searches: [async () => 'found'], answers: [], ...HAS_CHANNELS})).result, 'found')
  const busy = new Error('The tuners were busy.')
  assert.equal((await asked({searches: [async () => { throw busy }], answers: [], ...HAS_CHANNELS})).result, busy)
})

test('a later scan adds every frequency to the network that an install without TV leaves empty', async () => {
  const networks = []
  const muxes = []
  const client = {call: async (name, {conf, uuid} = {}) => {
    if (name.startsWith('mpegts/network/grid')) return {entries: networks}
    if (name.startsWith('mpegts/mux/grid')) return {entries: muxes}
    if (name === 'mpegts/network/create') return networks.push({...conf, uuid: 'n'}) && {uuid: 'n'}
    if (name === 'mpegts/network/mux_create') muxes.push({...conf, network_uuid: uuid})
    return {entries: []}
  }}
  const at = {client, freetvboxdUrl: 'http://127.0.0.1:9990'}
  await ensureNetwork(at)
  assert.deepEqual([networks.length, muxes.length], [1, 0])
  const tunings = [177500000, 191625000].map((frequency) => ({frequency, bandwidth: 7}))
  assert.deepEqual((await ensureNetwork({...at, tunings})).added, tunings.map(({frequency}) => frequency))
  assert.deepEqual([networks.length, muxes.length], [1, 2])
})

test('the steps of an install without TV stand in the recorder step, not in the search', () => {
  for (const label of ['Finish the TVHeadend set-up without TV channels', 'Play a test video without TV channels']) {
    assert.equal(installPlan.phases[phaseOfLabel({plan: installPlan, label})], 'Set up the recorder')
    assert.doesNotMatch(stepLine(label), /signal/)
  }
  assert.equal(phaseOfLabel({plan: installPlan, label: 'Play a test video'}), SCAN_PHASE)
})

test('the page names the aerial first and says what is different', () => {
  const [first] = signalPageText(noSignalPage({channels: 0}))
  assert.match(first, /aerial cable/)
  assert.equal(noSignalPage({channels: 0}).untested, null)
  assert.match(noSignalPage({channels: 0, isTrial: true}).untested, /hasn’t been tested/)
  assert.match(noSignalPage({channels: 0, waitsForImport: true}).later, /only after a channel scan/)
  const repair = noSignalPage({channels: 34, waitsForImport: true})
  assert.deepEqual([repair.later, repair.continueLabel], [null, 'Continue without a signal'])
})

test('only a new box with an untested version has the way back to Fetch', () => {
  assert.equal(noSignalPage({channels: 0}).backLabel, null)
  assert.equal(noSignalPage({channels: 34}).backLabel, null)
  const trial = noSignalPage({channels: 0, isTrial: true})
  assert.equal(trial.backLabel, 'Go back to Fetch')
  assert.match(trial.untested, /, click Go back to Fetch\./)
  assert.match(signalPageText(trial).at(-1), /, choose Go back to Fetch\./)
})

test('without TV, the phone line has no recording and no guide', () => {
  const phone = (facts) => finishSteps({address: 'box', ...facts})[1][1]
  assert.match(phone({isWithoutTv: true}), /to add radio and TV streams or use your phone as a remote\. The/)
  assert.match(phone({}), /to record, browse the guide/)
})

test('the last lines name the scan, the import and the untested TV', () => {
  assert.deepEqual(withoutTvLines({}), [])
  const titles = (facts) => withoutTvLines(facts).map(({title}) => title)
  assert.deepEqual(titles({isWithoutTv: true}), ['TV channels'])
  assert.deepEqual(titles({isWithoutTv: true, waitsForImport: true, needsTvTest: true}),
    ['TV channels', 'Recordings and settings', 'TV isn’t tested'])
})

test('the last lines name the backup file, the recordings, or both', () => {
  const words = (chosen) => withoutTvLines({isWithoutTv: true, ...waitingImport(chosen)}).at(-1).text
  const [bringIn, file] = [/Bring in recordings or settings/, /restore your backup file/]
  const says = (chosen) => [bringIn, file].map((each) => each.test(words(chosen)))
  assert.deepEqual(says({answers: {source: 'fetch', 'import-series': true}}), [true, false])
  assert.deepEqual(says({answers: {source: 'file', 'import-recordings': false}}), [false, true])
  assert.deepEqual(says({answers: {source: 'file', 'import-recordings': true}}), [true, true])
  assert.deepEqual(says({answers: {source: 'fresh', 'import-recordings': false}, isFileGone: true}), [false, true])
  assert.deepEqual(waitingImport(null), {waitsForImport: false, recordingsWait: false, fileWaits: false})
})

test('the command line names its own command, and the app its own buttons', () => {
  const facts = {isWithoutTv: true, waitsForImport: true}
  const textOf = (more) => withoutTvLines({...facts, ...more}).at(-1).text
  assert.match(textOf(), /open this installer again, choose “.+”, then “Bring in recordings or settings”\.$/)
  for (const more of [{}, {fileWaits: true, recordingsWait: true}]) {
    const text = textOf({...more, bringIn: inTheTerminal('192.0.2.41')})
    assert.match(text, /After the scan, run "freetvbox bring-in 192\.0\.2\.41"\./)
    assert.doesNotMatch(text, /installer|choose “/)
  }
})

test('a hard drive that was not read still gets its line, with and without a file', () => {
  const chosen = (source, isUnread) => ({answers: {source}, sources: {isUnread}})
  assert.deepEqual(waitingImport(chosen('fresh', false)), {waitsForImport: false, recordingsWait: false, fileWaits: false})
  assert.deepEqual(waitingImport(chosen('fresh', true)), {waitsForImport: true, recordingsWait: true, fileWaits: false})
  assert.deepEqual(waitingImport(chosen('file', true)), {waitsForImport: true, recordingsWait: true, fileWaits: true})
  assert.equal(isWaitingForChannels(chosen('fresh', true)), true)
  const unread = waitingImport({answers: {source: 'fresh'}, sources: {isFetchUnread: true}})
  assert.deepEqual(unread, {waitsForImport: true, recordingsWait: true, fileWaits: false})
  assert.match(withoutTvLines({isWithoutTv: true, ...unread}).at(-1).text, /Bring in recordings or settings/)
})

test('an import waits only if the person chose something', () => {
  const waits = (answers) => isWaitingForChannels(answers && {answers})
  assert.equal(waits(null), false)
  assert.equal(waits({source: 'fresh'}), false)
  assert.equal(waits({source: 'fetch', 'import-recordings': false}), false)
  assert.equal(waits({source: 'fetch', 'import-series': true}), true)
  assert.equal(waits({source: 'last-install'}), true)
  assert.equal(waits({source: 'file'}), true)
})

const pretendPlayer = (results) => {
  const state = {request: 0, tick: 0}
  return {sleep: async () => {}, askBox: async (request) => {
    if (!request.action) state.request += 1
    return 200
  }, readPlayer: async () => {
    const at = results[Math.max(state.request, 1) - 1] === 'works' ? state.tick += 1 : 0
    const isShown = results[Math.max(state.request, 1) - 1] !== 'hidden'
    return {state: 'playing', media: isShown ? 'recording' : 'live', request: state.request, audio_pid: 1,
      audio_type: 'AC3', height: 720, pts: 0, maker_pts: [at, at]}
  }}
}

test('the test video must play, and one that is not sure is tried twice', async () => {
  const outcome = async (results) => videoProblem(await tryVideo({recording: ID, ...pretendPlayer(results)}))
  assert.equal(await outcome(['works']), null)
  assert.equal(await outcome(['hidden', 'works']), null)
  assert.match(await outcome(['hidden', 'hidden']), /playback of the test video/)
  assert.match(await outcome(['still']), /no picture and no sound/)
  assert.match(videoProblem([]), /did not run/)
})

test('a video that plays is never called working TV', async () => {
  assert.equal(didTvWork(await tryVideo({recording: ID, ...pretendPlayer(['works'])})), false)
})

const playWith = async ({result, mustPlay = true}) => {
  const calls = []
  const shell = {run: async (command) => { calls.push(command); return {code: 0, output: ''} }}
  const client = {call: async (name) => { calls.push(name); return {uuid: ID} }}
  const tvHold = {release: async () => calls.push('release'), hold: async () => calls.push('hold'), beatAt: () => {}}
  const parts = await playTrialVideo({shell, client, ui: {}, video: Buffer.from('video'), address: 'box', tvHold,
    trialRun: {}, mustPlay, copy: async ({files}) => calls.push(files[0].path),
    play: async () => [{part: 'playback of the test video', result, detail: 'seen'}]}).catch((error) => error)
  return {calls, parts}
}

test('the entry and the file of the test video are removed after a pass and after a failure', async () => {
  for (const result of ['passed', 'failed', 'unsure']) {
    const {calls, parts} = await playWith({result})
    assert.equal(parts instanceof Error, result !== 'passed')
    assert.ok(calls.includes('idnode/delete'))
    assert.match(calls.at(-1), /^rm -f \S+\/recordings\/freetvbox-install-check\.ts$/)
  }
  assert.equal((await playWith({result: 'failed', mustPlay: false})).parts[0].result, 'failed')
})

const fingerprint = {files: {library: '1'}, identity: {factoryVersion: '1.0.9999'}}
const assessment = {fingerprint}
const savedTrial = () => JSON.parse(fs.readFileSync(path.join(boxDirectory(MAC), 'fingerprint.json'))).trialBoot
const parts = (result) => [{part: 'live TV', result, detail: ''}]

test('only a full trial that passed marks the factory version as good', async () => {
  const video = (result) => ({isWithoutSignal: true, tv: [{part: 'playback of the test video', result}]})
  const recording = {channel: '7', bytes: 2e6}
  assert.equal(trialResultOf(video('passed')).result, 'passed-without-tv')
  assert.equal(trialResultOf(video('failed')).result, 'failed')
  assert.equal(trialResultOf({tv: parts('failed'), recording}).result, 'failed')
  await saveBoxState({mac: MAC, state: {mac: MAC, firmware: 'untested'}})
  for (const summary of [video('passed'), video('failed'), {tv: parts('failed'), recording}]) {
    await saveTrialResult({mac: MAC, fingerprint, trial: trialResultOf(summary)})
    assert.equal((await loadBoxState(MAC)).untestedFiles, undefined)
  }
  await saveTrialResult({mac: MAC, fingerprint, trial: trialResultOf({tv: parts('passed'), recording})})
  assert.deepEqual((await loadBoxState(MAC)).untestedFiles, fingerprint.files)
})

const stopped = async ({stop, installed, memconfig}) => {
  const reverts = []
  const shell = {run: async () => ({code: 0, output: ''}), close: () => {}}
  const error = await stop({error: new Error('The test recording failed.'), assessment, trialRun: {session: shell},
    ui: {step: async (_label, work) => work(), info: () => {}, warn: () => {}},
    facts: {mac: MAC, installed, identity: fingerprint.identity, environment: {MEMCONFIG: memconfig}},
    revert: async () => { reverts.push('revert'); return {filesRemoved: true} }}).catch((reason) => reason)
  return {error, reverts}
}

test('a trial that stops never puts Fetch back on a box that ran Freetvbox', async () => {
  for (const stop of [failTrial, stopWithoutSignal]) {
    const {error, reverts} = await stopped({stop, installed: true, memconfig: FREETVBOX})
    assert.deepEqual(reverts, [])
    assert.ok(!['trial-reverted', 'trial-failed'].includes(error.code))
  }
})

test('a trial that stops puts Fetch back on a new box, and on one with old files in Service Mode', async () => {
  for (const stop of [failTrial, stopWithoutSignal]) {
    for (const installed of [false, true]) {
      const {error, reverts} = await stopped({stop, installed, memconfig: ORIGINAL})
      assert.deepEqual([reverts.length, error.code], [1, 'trial-reverted'])
    }
  }
  assert.equal(savedTrial().result, 'stopped')
  assert.equal(runsFreetvbox({installed: true, environment: {}}), false)
})

test('Stop with no signal does not say that Freetvbox failed on the box', async () => {
  const {error} = await stopped({stop: stopWithoutSignal, installed: false, memconfig: ORIGINAL})
  assert.equal(error.message, 'No TV signal, so the install stopped.')
  assert.match(error.advice, /Service Mode with the Fetch software/)
})

const recorder = ({channels, muxes = []}) => ({call: async (name) => {
  if (name.startsWith('channel/grid')) return {total: channels, entries: []}
  if (name.startsWith('mpegts/mux/grid')) return {entries: muxes}
  return {entries: []}
}})

test('an import from Fetch says that a channel scan comes first, and changes nothing', async () => {
  const shell = {run: async () => assert.fail('nothing is read or written')}
  await assert.rejects(planFetchImport({shell, client: recorder({channels: 0})}),
    {code: 'no-channels', message: 'The box has no TV channels yet.'})
})

test('the box page knows that a scan comes first', async () => {
  const shell = {run: async () => ({code: 0, output: MAC}), close: () => {}}
  const facts = await readBoxFacts({host: 'box', mac: MAC, connect: async () => shell, hasLogin: async () => true,
    readSets: async () => [], readFiles: async () => null,
    readPlan: () => planFetchImport({shell, client: recorder({channels: 0})})})
  assert.deepEqual([facts.needsScan, facts.sources], [true, null])
})

test('the steps that did not run are not ticked', async () => {
  const lines = []
  const ui = withStepNames({ui: {line: (text) => lines.push(text), step: async (_label, work) => work()}})
  await ui.step('Set up TVHeadend and scan channels', async () => {})
  ui.skipPhase(BRING_IN_PHASE)
  await ui.step('Copy the welcome video', async () => {})
  ui.finish()
  assert.deepEqual([RECORDING_PHASE, BRING_IN_PHASE], [5, 6])
  assert.equal(lines.at(-1), '- Bring in your recordings and settings (skipped)')
  assert.ok(lines.includes('✓ Find TV channels'))
})

test('a signal with no TV data counts as no signal', async () => {
  const {settleMuxes, NO_TV_DATA} = await import('../src/tvheadend.js')
  await assert.rejects(settleMuxes({client: recorder({channels: 0}), stopMs: 0,
    muxes: [{uuid: 'm', scan_result: 2, num_svc: 0, num_chn: 0, iptv_url: 'http://x/mux/177500000'}]}),
  {code: NO_TV_DATA})
})
