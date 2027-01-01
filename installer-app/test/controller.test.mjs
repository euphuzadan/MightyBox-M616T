import {test} from 'node:test'
import assert from 'node:assert/strict'
import {mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync} from 'node:fs'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {createController, compareVersions, boxView} from '../src/controller.js'
import {createFakeCore} from '../src/fake-core.js'
import {reachBox} from '../../installer/src/reach.js'
import {createRunLog} from '../../installer/src/run-log.js'
import {confirmOrAsk} from '../../installer/src/ssh-stop.js'
import {goodBackup} from '../../installer/test/backup-fixtures.js'

const makeController = ({env = {}, core, runLog} = {}) => {
  const events = []
  const copied = []
  const controller = createController({
    core: core ?? createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', ...env}}),
    appVersion: '0.108.0',
    platform: 'test',
    emit: (event) => events.push(event),
    writeClipboard: (text) => copied.push(text),
    runLog
  })
  return {controller, events, copied}
}

const makeRunLog = (t) => {
  const folder = mkdtempSync(path.join(os.tmpdir(), 'freetvbox-app-runs-'))
  t.after(() => rmSync(folder, {recursive: true, force: true}))
  const runLog = createRunLog({folder, version: '0.108.0'})
  runLog.start('app')
  return {runLog, files: () => readdirSync(folder).sort()
    .map((name) => readFileSync(path.join(folder, name), 'utf8'))}
}

const REPORT_BOX = {host: '192.0.2.52', mac: '02:00:00:00:00:52'}

test('a report is read first and goes to the clipboard only when the page takes it', async () => {
  const {controller, copied} = makeController()
  const {text, error} = await controller.readReport(REPORT_BOX)
  assert.equal(error, undefined)
  assert.match(text, /^\{\n[^]*"host": "192\.0\.2\.52"/)
  assert.deepEqual(copied, [])
  controller.copyReport()
  assert.deepEqual(copied, [`\`\`\`json\n${text}\n\`\`\`\n`])
})

test('the saved file has the report with no code block, and a cancel or a failed write is told apart', async (t) => {
  const folder = mkdtempSync(path.join(os.tmpdir(), 'freetvbox-report-file-'))
  t.after(() => rmSync(folder, {recursive: true, force: true}))
  const file = path.join(folder, 'freetvbox-report.txt')
  const {controller} = makeController()
  assert.deepEqual(await controller.saveReport({file}), {})
  const {text} = await controller.readReport(REPORT_BOX)
  assert.deepEqual(await controller.saveReport({file: null}), {})
  assert.deepEqual(await controller.saveReport({file}),
    {saved: {name: 'freetvbox-report.txt', folder: path.basename(folder)}})
  assert.equal(readFileSync(file, 'utf8'), `${text}\n`)
  assert.deepEqual(await controller.saveReport({file: path.join(folder, 'gone', 'x.txt')}), {isNotSaved: true})
})

test('two clicks read the box once, and a run on the box comes first', async () => {
  const reads = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller} = makeController({core: {...fake, readBoxReport: async (box) => {
    reads.push(box)
    return {text: 'x'}
  }}})
  await Promise.all([controller.readReport(REPORT_BOX), controller.readReport(REPORT_BOX)])
  assert.deepEqual(reads, [REPORT_BOX])
  const running = controller.run({...REPORT_BOX, action: 'repair'})
  assert.match((await controller.readReport(REPORT_BOX)).error.message, /already working/)
  await running
})

test('a report that stops says why, and a second try works', async (t) => {
  const {runLog, files} = makeRunLog(t)
  const {controller, copied} = makeController({runLog,
    env: {FREETVBOX_FAKE_REPORT: 'no-reply,other-computer'}})
  const first = await controller.readReport(REPORT_BOX)
  assert.match(first.error.advice, /Then click Try again\.$/)
  assert.equal(first.error.isOtherComputer, false)
  const second = await controller.readReport(REPORT_BOX)
  assert.match(second.error.advice, /computer that installed Freetvbox/)
  assert.equal(second.error.isOtherComputer, true)
  controller.copyReport()
  assert.deepEqual(copied, [])
  assert.ok((await controller.readReport(REPORT_BOX)).text)
  assert.match(files().join('\n'), /report started/)
})

const phaseStatuses = (events) => {
  const statuses = []
  for (const event of events) if (event.type === 'phase') statuses[event.index] = event.status
  return statuses
}

test('finding boxes labels each box with what the installer can do', async () => {
  const {controller} = makeController()
  const {boxes} = await controller.findBoxes()
  assert.deepEqual(boxes.map(({host, action}) => [host, action]),
    [['192.0.2.40', 'install'], ['192.0.2.52', 'update']])
})

test('a typed address must be an IPv4 address that answers', async () => {
  const {controller} = makeController()
  assert.equal((await controller.connect({address: 'fetch.local'})).error, 'invalid-address')
  assert.equal((await controller.connect({address: '198.51.100.7'})).error, 'no-answer')
  assert.equal((await controller.connect({address: ' 192.0.2.44 '})).box.kind, 'service-mode')
})

test('a box whose TV program is down can be listed, typed and updated', async () => {
  const silent = {host: '192.0.2.60', kind: 'installed', isSilent: true, mac: '02:00:00:00:00:60',
    version: '0.101.0', addresses: [{host: '192.0.2.60', network: 'Wi-Fi'}]}
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller} = makeController({core: {...fake, findBoxes: async () => [silent],
    probeHost: async ({host}) => host === silent.host ? silent : null}})
  const {boxes: [listed]} = await controller.findBoxes()
  assert.deepEqual([listed.kind, listed.action, listed.isSilent, listed.network],
    ['installed', 'update', true, 'Wi-Fi'])
  assert.equal((await controller.connect({address: silent.host})).box.action, 'update')
  const {result} = await controller.run({host: silent.host, mac: silent.mac, action: 'update'})
  assert.equal(result.address, silent.host)
})

test('the list of the app keeps the mark of a device that is probably not a Fetch box', async () => {
  const router = {host: '192.168.1.1', kind: 'service-mode', banner: 'router login:', isOther: true}
  assert.equal(boxView({found: router, appVersion: '1.0.0'}).isOther, true)
  assert.equal('isOther' in boxView({found: {...router, isOther: undefined}, appVersion: '1.0.0'}), false)
})

test('the app finds boxes whose TV program is down in the search and at a typed address', async () => {
  const {realCore} = await import('../src/core.js')
  const {findEveryBox, probeEveryBox} = await import('../../installer/src/silent-box.js')
  assert.equal(realCore.findBoxes, findEveryBox)
  assert.equal(realCore.probeHost, probeEveryBox)
})

const connectToServiceMode = async ({env, answer = true}) => {
  const {controller, events} = makeController({env})
  const reaching = controller.reach({address: '10.204.236.90'})
  while (!events.length) await new Promise((resolve) => setTimeout(resolve, 1))
  const busy = await controller.reach({address: '10.204.236.90'})
  assert.equal(busy.error, 'already-reaching')
  controller.answerPrompt({id: events[0].id, answer})
  return {events, reply: await reaching}
}

test('a Service Mode address asks once, then gives the box at its home address', async () => {
  const {events, reply} = await connectToServiceMode({})
  assert.equal(events[0].yesLabel, 'Continue')
  assert.deepEqual(events.slice(1).map(({type, text}) => [type, text]),
    [['connecting', 'Connecting to the box…'], ['connecting', 'Moving the box to your home network…']])
  assert.deepEqual([reply.box.host, reply.box.action, reply.isLeftover],
    ['192.0.2.40', 'install', false])
})

test('Cancel and each failure come back with a title and advice', async () => {
  const stopped = await connectToServiceMode({answer: false})
  assert.equal(stopped.reply.reason, 'cancelled')
  assert.deepEqual(stopped.reply.failure, {message: 'You cancelled, so nothing was changed on this computer.',
    advice: 'The installer needs the second network address to reach the box. Click Connect to try again.'})
  for (const reason of ['cancelled', 'refused', 'unavailable', 'address-taken', 'no-reply', 'no-lease', 'not-here',
    'other-network']) {
    const {reply} = await connectToServiceMode({env: {FREETVBOX_FAKE_REACH_FAIL: reason}})
    assert.deepEqual([reply.error, reply.reason], ['not-reached', reason])
    assert.ok(reply.failure.message && reply.failure.advice)
  }
  const {reply} = await connectToServiceMode({env: {FREETVBOX_FAKE_REACH_FAIL: 'leftover'}})
  assert.equal(reply.isLeftover, true)
})

test('an address from last time is told at the start', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_LEFTOVER: '10.204.236.91'}})
  assert.deepEqual(await controller.leftoverAddress(), {address: '10.204.236.91'})
  assert.deepEqual(await makeController().controller.leftoverAddress(), {address: null})
})

const findHidden = async ({env, answer = true}) => {
  const {controller, events} = makeController({env})
  const finding = controller.findHidden()
  while (!events.length) await new Promise((resolve) => setTimeout(resolve, 1))
  assert.equal((await controller.reach({address: '10.1.2.3'})).error, 'already-reaching')
  assert.equal(events[0].title, 'Let the installer find the box')
  controller.answerPrompt({id: events[0].id, answer})
  return finding
}

test('a black TV: one question, then each box at its home address with its MAC', async () => {
  const views = ({boxes}) => boxes.map(({host, mac, action}) => [host, mac, action])
  const first = ['192.0.2.40', '0c:56:5c:00:1a:2b', 'install']
  assert.deepEqual(views(await findHidden({})), [first])
  assert.deepEqual(views(await findHidden({env: {FREETVBOX_FAKE_HIDDEN: '2'}})),
    [first, ['192.0.2.77', '0c:56:5c:00:3c:4d', 'install']])
})

test('a black TV: No, no reply and a refused prompt each name the button to click', async () => {
  const no = await findHidden({answer: false})
  assert.equal(no.reason, 'cancelled')
  assert.match(no.failure.advice, /Click Find it for me to try again\./)
  const silent = await findHidden({env: {FREETVBOX_FAKE_HIDDEN: '0'}})
  assert.equal(silent.reason, 'hidden-no-reply')
  const refused = await findHidden({env: {FREETVBOX_FAKE_REACH_FAIL: 'refused'}})
  assert.equal(refused.reason, 'refused')
})

test('the search tells of a box that is near but not reachable', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_NEARBY: '1'}})
  assert.deepEqual(await controller.hasNearbyBox(), {isNearby: true})
  assert.deepEqual(await makeController().controller.hasNearbyBox(), {isNearby: false})
})

test('the box check gives the facts for the Confirm screen', async () => {
  const {controller} = makeController()
  const {facts} = await controller.checkBox({host: '192.0.2.40'})
  assert.deepEqual(facts, {model: 'Fetch Mighty (M616T)', factoryVersion: '1.0.1832', tested: true,
    trial: false, mac: '02:00:00:00:00:40', tuners: 4, freeGb: 812, sizeGb: 932, oldRecordings: 35,
    phoenixNotice: null, canGoBack: true})
})

test('PhoenixDVR files on the hard drive show a note and no question', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_PHOENIX: 'files'}})
  const {facts} = await controller.checkBox({host: '192.0.2.40'})
  assert.match(facts.phoenixNotice, /^PhoenixDVR files are on the hard drive\./)
  assert.equal(events.length, 0)
})

const checkWithStick = async (answer) => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_PHOENIX: 'stick'}})
  const {controller, events} = makeController({core: {...fake, install: (args) => {
    given.push(args.options.ignorePhoenixStick ?? false)
    return fake.install(args)
  }}})
  const checking = controller.checkBox({host: '192.0.2.40'})
  while (!events.length) await new Promise((resolve) => setTimeout(resolve, 1))
  controller.answerPrompt({id: events[0].id, answer})
  return {controller, events, given, reply: await checking}
}

test('a PhoenixDVR stick stops the check, and the advice names the buttons', async () => {
  const {events, reply} = await checkWithStick(false)
  assert.equal(events[0].title, 'Take the PhoenixDVR USB stick out')
  assert.equal(events[0].cautious, true)
  assert.equal(reply.error.message, 'The PhoenixDVR USB stick is in the box.')
  assert.match(reply.error.advice, /If this is not a PhoenixDVR stick, try again and choose Install anyway\.$/)
})

test('Install anyway goes on, and the install does not ask again', async () => {
  const {controller, given, reply} = await checkWithStick(true)
  assert.equal(reply.facts.phoenixNotice, null)
  await controller.run({host: '192.0.2.40', mac: reply.facts.mac, action: 'repair'})
  await controller.run({host: '192.0.2.40', mac: '02:00:00:00:00:77', action: 'repair'})
  assert.deepEqual(given, [true, false])
})

const SERVICE_BOX = {host: '192.0.2.40', mac: '02:00:00:00:00:40'}
const LAST_INSTALL = {source: 'last-install', 'restore-recordings': true, 'import-recordings': true}

const FRESH = {source: 'fresh', 'import-recordings': true}

const installWith = async ({controller, answers = FRESH}) => {
  await controller.checkBox(SERVICE_BOX)
  return controller.run({...SERVICE_BOX, action: 'install', answers})
}

test('the box check also reads where recordings and settings can come from', async () => {
  const read = async (kept) => {
    const {controller} = makeController({env: {FREETVBOX_FAKE_KEPT: kept}})
    return (await controller.checkBox(SERVICE_BOX)).sources
  }
  const all = await read('1')
  assert.deepEqual([all.lastInstall.recordings, all.fetch.recordings, all.file, all.isInstalled],
    [12, 32, null, false])
  assert.equal((await read('0')).lastInstall, null)
  assert.equal((await read('computer')).lastInstall.isOnComputer, true)
  assert.equal((await read('unread')).isUnread, true)
})

test('a backup file goes to the install only when it is the chosen source', async () => {
  const folder = await fs.mkdtemp(path.join(os.tmpdir(), 'backup-choice-'))
  const good = path.join(folder, 'freetvbox-backup-2026-12-21.json')
  const bad = path.join(folder, 'notes.json')
  await fs.writeFile(good, JSON.stringify(goodBackup()))
  await fs.writeFile(bad, '{}')
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_KEPT: '1'}})
  const {controller} = makeController({core: {...fake, install: (args) => {
    const {answers, backup} = args.options.chosen
    given.push([answers, backup?.name ?? null])
    return fake.install(args)
  }}})
  assert.deepEqual(await controller.chooseBackup({file: null}), {})
  assert.equal((await controller.chooseBackup({file: bad})).error.message,
    'That file is not a compatible backup.')
  await controller.checkBox(SERVICE_BOX)
  const early = await controller.run({...SERVICE_BOX, action: 'install', answers: {source: 'file'}})
  assert.match(early.error.message, /doesn't have your choices/)
  const {file} = await controller.chooseBackup({file: good})
  assert.equal(file.name, 'freetvbox-backup-2026-12-21.json')
  assert.equal((await controller.checkBox(SERVICE_BOX)).sources.file.name, file.name)
  for (const source of ['last-install', 'file', 'fresh']) {
    await installWith({controller, answers: {source, 'import-series': true, 'import-recordings': false}})
  }
  assert.deepEqual(given, ['last-install', 'file', 'fresh'].map((source) =>
    [{source, 'import-recordings': false}, source === 'file' ? file.name : null]))
  await fs.rm(folder, {recursive: true})
})

test('an install without choices for that box stops before it starts', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller} = makeController({core: {...fake, install: () => assert.fail('it installed')}})
  const messages = []
  const run = async (args) => messages.push((await controller.run({...SERVICE_BOX, action: 'install',
    answers: LAST_INSTALL, ...args})).error.message)
  await run({})
  await controller.checkBox(SERVICE_BOX)
  await run({answers: {source: 'elsewhere'}})
  await run({mac: '02:00:00:00:00:77'})
  assert.equal(messages.length, 3)
  for (const message of messages) assert.match(message, /doesn't have your choices for this box/)
})

test('an install with Confirm-screen answers runs to Done with no questions', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_KEPT: '1'}})
  const {result} = await installWith({controller, answers: {source: 'fetch',
    'import-recordings': true, 'import-favourites': true, 'import-series': false,
    'not-a-question': true}})
  assert.equal(events.filter(({type}) => type === 'prompt').length, 0)
  assert.deepEqual(result.autoPicks, [{label: 'Fetch favourite 8', picked: '3 SBS ONE HD'}])
  assert.deepEqual(result.across.cameBack, ['34 TV channels and 32 Fetch recordings.',
    '19 favourite channels.'])
})

test('an update brings nothing across and asks nothing', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_KEPT: '1'}})
  const {result} = await controller.run({host: '192.0.2.52', action: 'update',
    answers: LAST_INSTALL})
  assert.equal(events.filter(({type}) => type === 'prompt').length, 0)
  assert.deepEqual(result.autoPicks, [])
  assert.equal(result.across, null)
})

test('a box that fails the check shows the reason and the advice', async () => {
  const {controller} = makeController()
  const {error} = await controller.checkBox({host: '192.0.2.99'})
  assert.equal(error.message, 'This is not a Fetch Mighty (model M616T).')
  assert.equal(error.advice, 'Freetvbox supports the Fetch Mighty (M616T) only. Nothing was changed.')
})

test('a stop at the memory setting offers the details, and they hold the boot facts', async (t) => {
  const {runLog} = makeRunLog(t)
  const stop = Object.assign(new Error('The boot settings have no memory setting (MEMCONFIG).'), {
    advice: 'Nothing was changed. To help add support for this box, run "freetvbox doctor ' +
      '<address>" and add its output to a bug report.',
    boxDetails: ['Boot settings, copy 1: MEMCONFIG is missing', 'BOARDSN=709070001234']})
  const core = {...createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}}),
    check: async () => { throw stop }}
  const {controller, copied} = makeController({core, runLog})
  const {error} = await controller.checkBox({host: '192.0.2.40'})
  assert.equal(error.hasLog, true)
  assert.equal(error.advice, 'Nothing was changed. To help add support for this box, click “Copy ' +
    'the details for a bug report” and add them to a bug report.')
  controller.details()
  assert.match(copied[0], /copy 1: MEMCONFIG is missing/)
  assert.doesNotMatch(copied[0], /709070001234/)
})

test('a stop that has a way back to Fetch carries the box to it, twice', async () => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_OLDER: '1'}})
  const {controller, events} = makeController({core: {...fake,
    goBackToFetch: async ({host, mac}) => given.push([host, mac])}})
  for (const count of [1, 2]) {
    const {error} = await controller.checkBox({host: '192.0.2.40'})
    assert.deepEqual(error.olderBox, {mac: '02:00:00:00:00:40'})
    assert.equal(error.advice, 'Nothing was changed. We recommend going back to Fetch. To do that, ' +
      'search for the box again and choose it. A future update from Fetch may close Service Mode. If that happens, ' +
      'you won\'t be able to install Freetvbox later.')
    const reply = controller.goBackToFetch({host: '192.0.2.40', mac: error.olderBox.mac})
    controller.answerPrompt({id: events.at(-1).id, answer: true})
    assert.deepEqual(await reply, {})
    assert.equal(given.length, count)
  }
  assert.deepEqual(given[0], ['192.0.2.40', '02:00:00:00:00:40'])
})

test('files that stay after the way back reach the window, and only then', async () => {
  for (const [env, expected] of [[{FREETVBOX_FAKE_FILES_STAY: '1'}, {filesStay: true}], [{}, {}]]) {
    const {controller, events} = makeController({env: {FREETVBOX_FAKE_OLDER: 'files', ...env}})
    const reply = controller.goBackToFetch({host: '192.0.2.40', mac: '02:00:00:00:00:40'})
    controller.answerPrompt({id: events.at(-1).id, answer: true})
    assert.deepEqual(await reply, expected)
  }
})

test('a way back that is cut leaves an uninstall that the list can finish', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_OLDER: 'files', FREETVBOX_FAKE_FETCH_CUT: '1'}})
  const reply = controller.goBackToFetch({host: '192.0.2.40', mac: '02:00:00:00:00:40'})
  controller.answerPrompt({id: events.at(-1).id, answer: true})
  assert.match((await reply).error.message, /couldn't confirm/)
  const [box] = (await controller.findBoxes()).boxes
  assert.deepEqual([box.kind, box.uninstall, box.level], ['unfinished', 'stopped', 'a'])
})

test('the stage of the way back reaches the window', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_OLDER: '1'}})
  const {controller, events} = makeController({core: {...fake,
    goBackToFetch: async ({onStage}) => onStage('Stage 4 of 9: deleting Freetvbox files')}})
  const reply = controller.goBackToFetch({host: '192.0.2.40', mac: '02:00:00:00:00:40'})
  controller.answerPrompt({id: events.at(-1).id, answer: true})
  await reply
  assert.ok(events.some(({type, text}) => type === 'going-back' && text === 'Stage 4 of 9: deleting Freetvbox files…'))
})

test('a way back that changed other settings says to leave the box on, and marks the stop', async () => {
  const {controller, events} = makeController({core: createFakeCore({env: {
    FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_OLDER: '1', FREETVBOX_FAKE_FETCH_CHANGED: '1'}})})
  const reply = controller.goBackToFetch({host: '192.0.2.40', mac: '02:00:00:00:00:40'})
  controller.answerPrompt({id: events.at(-1).id, answer: true})
  const {error} = await reply
  assert.deepEqual([error.mustStayOn, error.hasLog], [true, true])
  assert.match(error.advice, /^Leave the box on\. Don't switch it off at the wall\. To get help, click “Copy/)
})

test('a stop with no way back does not offer one', async () => {
  const {controller} = makeController()
  assert.equal((await controller.checkBox({host: '192.0.2.99'})).error.olderBox, null)
})

test('an install against the fake box runs all 8 parts and returns the Done details', async () => {
  const {controller, events} = makeController()
  const {result} = await installWith({controller, answers: {source: 'fresh', 'import-recordings': true}})
  assert.deepEqual(result, {address: '192.0.2.40', wifiAddress: '192.0.2.41',
    webApp: 'http://192.0.2.41/', remoteLearnt: true, welcomeWaits: true, channels: 34,
    weakNotice: '', packagesNotice: '', isWithoutTv: false, withoutTv: [],
    mac: '02:00:00:00:00:40', autoPicks: [], across: {isBack: false,
      cameBack: ['34 TV channels and 32 Fetch recordings.'], missing: [], setAgain: [],
      onDrive: ['Your Fetch settings. Freetvbox isn’t using them.'], onComputer: [],
      mustRestart: false, later: 'To bring any of it in later, choose “Freetvbox is already on ' +
        'my box” in this installer, then “Bring in recordings or settings”.'}})
  assert.deepEqual(phaseStatuses(events), Array(8).fill('done'))
  assert.equal(events[0].type, 'start')
  assert.ok(events.some(({type, file}) => type === 'progress' && file))
  assert.ok(events.some(({type, kind}) => type === 'progress' && kind === 'signal-search'))
})

test('a failed install stops at its part with GUI advice, and Try again finishes it', async (t) => {
  const {runLog} = makeRunLog(t)
  const {controller, events, copied} = makeController({runLog, env: {FREETVBOX_FAKE_FAIL: 'Find TV channels'}})
  const first = await installWith({controller})
  assert.deepEqual(first.error, {message: 'No TV signal on any frequency.',
    advice: 'Check that the aerial cable is in the RF IN socket on the back of the box. ' +
      'Then click Try again.'})
  assert.deepEqual(phaseStatuses(events).slice(0, 5), ['done', 'done', 'done', 'done', 'failed'])
  controller.details()
  assert.match(copied[0], /Result: install: stopped: .*No TV signal on any frequency\. Total/)
  assert.match(copied[0], /✗ Find TV channels on each frequency/)
  const second = await controller.run({...SERVICE_BOX, action: 'install', answers: FRESH})
  assert.ok(second.result)
})

const UNFINISHED_MAC = '02:00:00:00:00:52'

test('an install that stops is unfinished with its answers, and is forgotten once it is done', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_FAIL: 'Find TV channels'}})
  const unfinished = async () => (await controller.findBoxes()).boxes[1].unfinished
  const answers = {source: 'fresh', 'import-recordings': true}
  const run = (more) => controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'install',
    answers, ...more})
  assert.equal(await unfinished(), null)
  await controller.checkBox({host: '192.0.2.52'})
  await run()
  assert.deepEqual(await unfinished(), {action: 'install', answers, backupFile: null, withoutTv: false,
    settingsCame: false, installId: null})
  assert.ok((await run({isCarryingOn: true})).result)
  assert.equal(await unfinished(), null)
})

test('Finish the install leaves out what the first try already brought back', async () => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_UNFINISHED: 'install'}})
  const lastInstall = {recordings: 0, hasSettings: false, isOnComputer: false, isRest: false,
    savedOn: '21 December 2026, 9:40 pm', savedAt: 0, sets: []}
  const carryOn = async (found) => {
    const {controller} = makeController({core: {...fake,
      readInstallSources: async () => ({lastInstall: null, fetch: null, file: null, isUnread: false, ...found}),
      install: async (args) => {
        given.push(args.options.chosen.answers)
        return fake.install(args)
      }}})
    await fake.noteUnfinishedInstall({mac: UNFINISHED_MAC, action: 'install', answers: {source: 'last-install'}})
    await controller.checkBox({host: '192.0.2.52'})
    return controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'install',
      isCarryingOn: true, answers: {source: 'last-install', 'restore-recordings': true,
        'import-recordings': false}})
  }
  assert.ok((await carryOn({})).result)
  assert.ok((await carryOn({lastInstall: {...lastInstall, hasSettings: true}})).result)
  assert.ok((await carryOn({isSettled: true, lastInstall: {...lastInstall, hasSettings: true}})).result)
  assert.deepEqual(given, [{source: 'fresh'}, {source: 'last-install'}, {source: 'fresh'}])
})

test('Finish the install keeps the settings on a box that has them back, also when the backup file is gone', async (t) => {
  const folder = mkdtempSync(path.join(os.tmpdir(), 'freetvbox-app-backup-'))
  t.after(() => rmSync(folder, {recursive: true, force: true}))
  const saved = path.join(folder, 'freetvbox-backup.json')
  writeFileSync(saved, JSON.stringify(goodBackup()))
  const finish = async ({backupFile, isSettled, source = 'file'}) => {
    const given = []
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
    const answers = {source, 'import-recordings': true}
    await fake.noteUnfinishedInstall({mac: UNFINISHED_MAC, action: 'install', answers, backupFile})
    const {controller} = makeController({core: {...fake,
      readInstallSources: async () => ({lastInstall: null, isUnread: false, isSettled,
        fetch: {recordings: 3, series: 2, favourites: 0}}),
      install: async (args) => {
        given.push(args.options.chosen)
        return fake.install(args)
      }}})
    await controller.checkBox({host: '192.0.2.52'})
    const reply = await controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'install',
      isCarryingOn: true, answers})
    return {reply, chosen: given[0]}
  }
  for (const backupFile of [saved, path.join(folder, 'gone.json')]) {
    const {reply, chosen} = await finish({backupFile, isSettled: true})
    assert.ok(reply.result, JSON.stringify(reply.error))
    assert.deepEqual([chosen.answers, chosen.isFileGone], [{source: 'fresh', 'import-recordings': true}, false])
  }
  assert.equal((await finish({source: 'fetch', isSettled: true})).chosen.answers.source, 'fresh')
  assert.equal((await finish({backupFile: saved, isSettled: false})).chosen.answers.source, 'file')
  assert.ok((await finish({backupFile: path.join(folder, 'gone.json'), isSettled: false})).reply.error)
})

test('a choice whose settings did not come back stays, at Try again and after a new start', async (t) => {
  const folder = mkdtempSync(path.join(os.tmpdir(), 'freetvbox-app-choice-'))
  t.after(() => rmSync(folder, {recursive: true, force: true}))
  const file = path.join(folder, 'freetvbox-backup.json')
  writeFileSync(file, JSON.stringify(goodBackup()))
  const set = {id: '2', recordings: 0, hasSettings: true, isRest: false, isOnComputer: false,
    savedOn: '21 December 2026, 9:40 pm', savedAt: 0, sets: [{id: '2', recordings: 0, hasSettings: true}]}
  const box = {host: '192.0.2.52', mac: UNFINISHED_MAC}
  const sourcesOf = async ({source, label, comesBack = false, list = {}}) => {
    const given = []
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
    const core = {...fake,
      readInstallSources: async () => ({lastInstall: set, fetch: null, isUnread: false, isSettled: true, ...list}),
      install: async ({ui, options}) => {
        given.push(options.chosen.answers.source)
        await ui.step(label, async () => {})
        if (comesBack) {
          await fake.noteUnfinishedInstall({...await fake.unfinishedInstall(box.mac), mac: box.mac, settingsCame: true})
        }
        throw new Error('The box closed the connection.')
      }}
    const answers = {source}
    const first = makeController({core}).controller
    await first.checkBox(box)
    if (source === 'file') await first.chooseBackup({file})
    await first.run({...box, action: 'install', answers})
    await first.run({...box, action: 'install', answers, isCarryingOn: true})
    const next = makeController({core}).controller
    const {unfinished} = await next.checkBox(box)
    if (unfinished) await next.run({...box, ...unfinished, isCarryingOn: true})
    return given
  }
  for (const source of ['file', 'last-install']) {
    assert.deepEqual(await sourcesOf({source, label: 'Copy Freetvbox to the box'}), [source, source, source])
    assert.deepEqual(await sourcesOf({source, label: 'Check the box'}), [source, source])
    for (const isSettled of [true, false]) {
      assert.deepEqual(await sourcesOf({source, label: 'Copy the welcome video', comesBack: true, list: {isSettled}}),
        [source, 'fresh', 'fresh'])
    }
  }
})

test('a note whose settings came back is not offered once Freetvbox is gone, so a kept set comes first', async () => {
  const checked = async ({settingsCame, installed}) => {
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
    const mac = SERVICE_BOX.mac
    await fake.noteUnfinishedInstall({mac, action: 'install', answers: {source: 'file'}, settingsCame})
    const {controller} = makeController({core: {...fake, check: async (args) => ({...await fake.check(args), installed})}})
    const {unfinished} = await controller.checkBox(SERVICE_BOX)
    return [Boolean(unfinished), Boolean(await fake.unfinishedInstall(mac))]
  }
  assert.deepEqual(await checked({settingsCame: true, installed: false}), [false, false])
  assert.deepEqual(await checked({settingsCame: true, installed: true}), [true, true])
  assert.deepEqual(await checked({settingsCame: false, installed: false}), [true, true])
})

test('a check that gets no reply says so, and another failure does not', async () => {
  const checked = async (error) => {
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
    const {controller} = makeController({core: {...fake, check: async () => { throw error }}})
    return (await controller.checkBox(SERVICE_BOX)).error.isNoReply
  }
  const slow = Object.assign(new Error('Timed out'), {code: 'timeout'})
  assert.equal(await checked(slow), true)
  assert.equal(await checked(new Error('Check the box: Timed out', {cause: slow})), true)
  assert.equal(await checked(new Error('This is not a Fetch Mighty.')), false)
})

const retried = async ({action, read, first, second, answers}) => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const state = {list: first, hasFailed: false}
  const work = (real) => async (args) => {
    const chosen = args.chosen ?? args.options.chosen
    given.push([chosen.answers.source, chosen.sources.lastInstall?.id ?? null])
    if (state.hasFailed) return real(args)
    Object.assign(state, {list: second, hasFailed: true})
    throw new Error('The box closed the connection.')
  }
  const {controller} = makeController({core: {...fake, install: work(fake.install),
    bringInOnBox: work(fake.bringInOnBox), readInstallSources: async () => state.list,
    readBoxFacts: async () => ({signedIn: true, sources: {...state.list, isLater: true}})}})
  const box = action === 'install' ? SERVICE_BOX : BOX
  await controller[read](box)
  assert.ok((await controller.run({...box, action, answers})).error)
  return {given, reply: await controller.run({...box, action, answers, isCarryingOn: true})}
}

test('Try again reads the sources again, and never takes another install than the chosen one', async () => {
  const install = (id, more) => ({id, recordings: 0, hasSettings: true, isRest: false, isOnComputer: false,
    savedOn: '21 December 2026, 9:40 pm', savedAt: 0, sets: [{id, recordings: 0, hasSettings: true}], ...more})
  const list = (lastInstall) => ({lastInstall, fetch: null, file: null, isUnread: false})
  const answers = {source: 'last-install'}
  for (const [action, read] of [['install', 'checkBox'], ['bring-in', 'readFacts']]) {
    const tried = async (second) => (await retried({action, read, answers, first: list(install('2')),
      second: list(second)})).given.at(-1)
    assert.deepEqual(await tried(null), ['fresh', null], action)
    assert.deepEqual(await tried(install('1')), ['fresh', '1'], action)
    assert.deepEqual(await tried(install('3', {earlier: [install('2')]})), ['earlier-2', '3'], action)
  }
  const settled = (await retried({action: 'bring-in', read: 'readFacts', answers, first: {...list(install('2')), isSettled: true},
    second: {...list(install('2')), isSettled: true}})).given.at(-1)
  assert.deepEqual(settled, ['last-install', '2'])
  const unread = await retried({action: 'install', read: 'checkBox', answers, first: list(install('2')),
    second: {...list(null), isUnread: true}})
  assert.match(unread.reply.error.message, /couldn’t be read/)
  assert.equal(unread.given.length, 1)
})

test('Try again never takes a recording or a setting that nobody was asked about', async () => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const state = {list: {lastInstall: null, fetch: null, file: null, isUnread: true}}
  const {controller} = makeController({core: {...fake, readInstallSources: async () => state.list,
    install: async (args) => {
      given.push(args.options.chosen.answers)
      if (given.length > 1) return fake.install(args)
      state.list = {...state.list, isUnread: false, fetch: {recordings: 32, series: 14, favourites: 3}}
      throw new Error('The box closed the connection.')
    }}})
  await controller.checkBox(SERVICE_BOX)
  for (const source of ['fresh', 'fetch']) {
    given.length = 0
    const run = {...SERVICE_BOX, action: 'install', answers: {source}}
    assert.ok((await controller.run(run)).error)
    assert.ok((await controller.run({...run, isCarryingOn: true})).result)
    assert.ok(Object.values(given.at(-1)).every((answer) => answer !== true), JSON.stringify(given))
    assert.equal(given.at(-1)['import-recordings'], false)
  }
})

test('the old Fetch recordings go only with the typed word, and Try again keeps it', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_OLD_FETCH: '1',
    FREETVBOX_FAKE_FAIL: 'Delete the old Fetch'}})
  const {facts} = await controller.readFacts(BOX)
  assert.equal(facts.fetchFiles.recordings, 560)
  const run = (more) => controller.run({...BOX, action: 'clear-fetch', ...more})
  assert.ok((await run({})).error)
  assert.ok((await run({typed: 'yes'})).error)
  assert.ok((await run({typed: 'delete'})).error)
  assert.deepEqual((await run({typed: 'delete', isCarryingOn: true})).result,
    {recordings: 560, freed: '707 GB', free: '740 GB',
      stays: 'Other files of the Fetch software take up 189 GB. They stay on the hard drive.'})
  assert.ok(events.some(({kind, freed}) => kind === 'clear' && freed))
  assert.equal((await controller.readFacts(BOX)).facts.fetchFiles, null)
})

test('a delete of old Fetch recordings leaves the note of an unfinished install', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_UNFINISHED: 'install', FREETVBOX_FAKE_OLD_FETCH: '1'}})
  assert.ok((await controller.run({...BOX, action: 'clear-fetch', typed: 'delete'})).result)
  assert.equal((await controller.findBoxes()).boxes[1].unfinished.action, 'install')
})

test('an install that stops at Check the box leaves nothing to finish', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_FAIL: 'Check the box'}})
  await controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'repair'})
  assert.equal((await controller.findBoxes()).boxes[1].unfinished, null)
})

test('an earlier unfinished install stays when the next try stops at Check the box', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_FAIL: 'Check the box',
    FREETVBOX_FAKE_UNFINISHED: 'install'}})
  await controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'install', isCarryingOn: true})
  assert.equal((await controller.findBoxes()).boxes[1].unfinished.action, 'install')
})

test('an uninstall forgets an unfinished install', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_UNFINISHED: 'install'}})
  await controller.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'uninstall', keep: true})
  assert.equal((await controller.findBoxes()).boxes[1].unfinished, null)
})

test('going back to Fetch asks first, and Cancel does nothing', async () => {
  const given = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller, events} = makeController({core: {...fake, goBackToFetch: async ({host, mac}) => given.push([host, mac])}})
  const ask = async (answer) => {
    const reply = controller.goBackToFetch({host: '192.0.2.40', mac: UNFINISHED_MAC})
    controller.answerPrompt({id: events.at(-1).id, answer})
    return reply
  }
  assert.deepEqual(await ask(false), {cancelled: true})
  assert.deepEqual(given, [])
  assert.deepEqual(await ask(true), {})
  assert.deepEqual(given, [['192.0.2.40', UNFINISHED_MAC]])
})

test('while the box goes back to Fetch no install starts, and the last install is forgotten', async () => {
  const gate = {}
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_STOPPED_SERVICE: '1'}})
  const {controller, events} = makeController({core: {...fake, install: () => assert.fail('it installed'),
    goBackToFetch: () => new Promise((resolve) => { gate.open = resolve })}})
  const {unfinished} = await controller.checkBox(SERVICE_BOX)
  assert.equal(unfinished.action, 'install')
  const reply = controller.goBackToFetch(SERVICE_BOX)
  assert.equal(controller.isRunning(), false)
  controller.answerPrompt({id: events.at(-1).id, answer: true})
  await waitFor(() => gate.open)
  assert.deepEqual([events.at(-1).type, controller.isRunning(), controller.runningAction()],
    ['going-back', true, 'back-to-fetch'])
  assert.match((await controller.run({...SERVICE_BOX, action: 'install', answers: FRESH})).error.message, /already working/)
  assert.match((await controller.goBackToFetch(SERVICE_BOX)).error.message, /already working/)
  gate.open()
  assert.deepEqual([await reply, controller.isRunning()], [{}, false])
  assert.equal((await controller.checkBox(SERVICE_BOX)).unfinished, null)
})

const fileSetUp = async ({env, core = {}} = {}) => {
  const folder = await fs.mkdtemp(path.join(os.tmpdir(), 'backup-note-'))
  const file = path.join(folder, 'freetvbox-backup-2026-12-21.json')
  await fs.writeFile(file, JSON.stringify(goodBackup()))
  const notes = new Map()
  const make = (more) => {
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', ...env, ...more}})
    return makeController({core: {...fake, unfinishedInstall: async (mac) => notes.get(mac) ?? null,
      noteUnfinishedInstall: async ({mac, ...note}) => { notes.set(mac, note) },
      forgetUnfinishedInstall: async (mac) => { notes.delete(mac) }, ...core}}).controller
  }
  return {folder, file, notes, make}
}

test('a backup file is remembered only when the settings come from it', async () => {
  const {folder, file, notes, make} = await fileSetUp()
  const stopped = make({FREETVBOX_FAKE_FAIL: 'Find TV'})
  await stopped.checkBox(SERVICE_BOX)
  await stopped.chooseBackup({file})
  await stopped.run({...SERVICE_BOX, action: 'install', answers: FRESH})
  assert.equal(notes.get(SERVICE_BOX.mac).backupFile, null)
  await fs.rm(folder, {recursive: true})
  const later = make()
  await later.checkBox(SERVICE_BOX)
  assert.ok((await later.run({...SERVICE_BOX, action: 'install', answers: FRESH, isCarryingOn: true})).result)
})

test('a backup file that is gone is named with its folder, and works once it is back', async () => {
  const {folder, file, notes, make} = await fileSetUp()
  const stopped = make({FREETVBOX_FAKE_FAIL: 'Find TV'})
  await stopped.checkBox(SERVICE_BOX)
  await stopped.chooseBackup({file})
  const run = {...SERVICE_BOX, action: 'install', answers: {source: 'file'}, isCarryingOn: true}
  await stopped.run(run)
  assert.equal(notes.get(SERVICE_BOX.mac).backupFile, file)
  await fs.rename(file, `${file}.away`)
  const later = make()
  await later.checkBox(SERVICE_BOX)
  const {error} = await later.run(run)
  assert.ok(error.message.includes(path.basename(file)))
  assert.ok(error.advice.includes(`\`${folder}\``))
  await fs.rename(`${file}.away`, file)
  assert.ok((await later.run(run)).result)
  await fs.rm(folder, {recursive: true})
})

test('without TV channels a file row with no file does not stop the install, again and again', async () => {
  const {folder, notes, make} = await fileSetUp()
  const controller = make({FREETVBOX_FAKE_FAIL: 'Copy Freetvbox,Start TVHeadend'})
  const run = {...SERVICE_BOX, action: 'install', answers: {source: 'file', 'import-recordings': true}, withoutTv: true}
  await controller.checkBox(SERVICE_BOX)
  assert.match((await controller.run(run)).error.message, /Copy Freetvbox/)
  assert.match((await controller.run({...run, isCarryingOn: true})).error.message, /Start TVHeadend/)
  const {unfinished} = await controller.checkBox(SERVICE_BOX)
  const {result} = await controller.run({...SERVICE_BOX, ...unfinished, isCarryingOn: true})
  assert.equal(result.isWithoutTv, true)
  assert.doesNotMatch(JSON.stringify(result.withoutTv), /backup file/)
  assert.equal(notes.has(SERVICE_BOX.mac), false)
  await fs.rm(folder, {recursive: true})
})

test('a backup file that is gone stops an install only when the install uses it', async () => {
  const {folder, file, notes, make} = await fileSetUp()
  const run = {...SERVICE_BOX, action: 'install', answers: {source: 'file', 'import-recordings': true}, withoutTv: true}
  const stopped = make({FREETVBOX_FAKE_FAIL: 'Start TVHeadend'})
  await stopped.checkBox(SERVICE_BOX)
  await stopped.chooseBackup({file})
  assert.ok((await stopped.run(run)).error)
  await fs.rename(file, `${file}.away`)
  const later = make({FREETVBOX_FAKE_FAIL: 'Start TVHeadend'})
  const {unfinished} = await later.checkBox(SERVICE_BOX)
  const carryOn = {...SERVICE_BOX, ...unfinished, isCarryingOn: true}
  assert.match((await later.run(carryOn)).error.message, /Start TVHeadend/)
  assert.equal(notes.get(SERVICE_BOX.mac).backupFile, file)
  assert.match((await later.run({...carryOn, withoutTv: false})).error.message, /can't be read/)
  const {result} = await later.run(carryOn)
  assert.match(JSON.stringify(result.withoutTv), /Bring in recordings or settings.*restore your backup file/)
  await fs.rm(folder, {recursive: true})
})

test('without TV channels an unread hard drive does not stop Try again', async () => {
  for (const withoutTv of [true, false]) {
    const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_KEPT: 'unread',
      FREETVBOX_FAKE_FAIL: 'Start TVHeadend'}})
    const {controller} = makeController({core: fake})
    const run = {...SERVICE_BOX, action: 'install', answers: FRESH, withoutTv}
    await controller.checkBox(SERVICE_BOX)
    assert.ok((await controller.run(run)).error)
    const {result, error} = await controller.run({...run, isCarryingOn: true})
    assert.equal(withoutTv ? result?.isWithoutTv : /couldn’t be read/.test(error?.message), true)
  }
})

test('a backup file stays for the same box, and goes when another box is checked', async () => {
  const {folder, file, make} = await fileSetUp()
  const controller = make()
  await controller.checkBox(SERVICE_BOX)
  await controller.chooseBackup({file})
  assert.ok((await controller.checkBox(SERVICE_BOX)).sources.file)
  assert.equal((await controller.checkBox({host: '192.0.2.45'})).sources.file, null)
  assert.equal((await controller.checkBox(SERVICE_BOX)).sources.file, null)
  await fs.rm(folder, {recursive: true})
})

test('Cancel at the code from the TV changes nothing and shows no failure', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_NEW_COMPUTER: '1'}})
  const reading = controller.readFacts({host: '192.0.2.52', mac: UNFINISHED_MAC, mayAsk: true})
  await waitFor(() => events.length)
  controller.answerPrompt({id: events[0].id, answer: null})
  assert.equal((await reading).cancelled, true)
  const noCode = Object.assign(new Error('No code was typed.'), {code: 'no-code'})
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const update = makeController({core: {...fake, install: async () => { throw noCode }}}).controller
  assert.deepEqual(await update.run({host: '192.0.2.52', mac: UNFINISHED_MAC, action: 'update'}), {cancelled: true})
  assert.equal((await update.findBoxes()).boxes[1].unfinished, null)
})

test('a trial that stopped tells whether the box is back in Service Mode', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  for (const [code, trial] of [['trial-reverted', 'reverted'], ['trial-failed', 'failed'], ['other', undefined]]) {
    const {controller} = makeController({core: {...fake,
      install: async () => { throw Object.assign(new Error('The trial failed.'), {code}) }}})
    assert.equal((await installWith({controller})).trial, trial)
  }
})

const sshStoppedCore = (fake) => ({...fake, install: async (args) => {
  let failures = 1
  await confirmOrAsk({ui: args.ui, tvWorked: true, resume: async () => {},
    remove: async () => ({filesRemoved: true}), confirm: async () => {
      if (failures-- > 0) throw Object.assign(new Error('refused'), {code: 'ssh-stopped', sshCause: 'blocked'})
    }})
  return fake.install(args)
}})

const stoppedAtSsh = async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller, events} = makeController({core: sshStoppedCore(fake)})
  const running = installWith({controller})
  await waitFor(() => events.some(({kind}) => kind === 'ssh-stop'))
  return {controller, events, running, page: events.find(({kind}) => kind === 'ssh-stop')}
}

test('Try again on the SSH page finishes the same install', async () => {
  const {controller, running, page} = await stoppedAtSsh()
  assert.match(page.page.cause, /port 22/)
  assert.equal(controller.isOnSshPage(), true)
  controller.answerPrompt({id: page.id, answer: 'again'})
  assert.equal(controller.isOnSshPage(), false)
  assert.ok((await running).result)
})

test('a dismissed SSH page keeps Freetvbox, and Remove takes a second yes', async () => {
  const kept = await stoppedAtSsh()
  kept.controller.answerPrompt({id: kept.page.id, answer: null})
  assert.equal((await kept.running).trial, 'kept')
  const {controller, events, running, page} = await stoppedAtSsh()
  controller.answerPrompt({id: page.id, answer: 'remove'})
  await waitFor(() => events.some(({yesLabel}) => yesLabel === 'Remove Freetvbox'))
  const {id, cautious} = events.find(({yesLabel}) => yesLabel === 'Remove Freetvbox')
  assert.equal(cautious, true)
  controller.answerPrompt({id, answer: true})
  assert.equal((await running).trial, 'removed')
})

test('skipped weak channels reach the Done screen', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_WEAK: '1'}})
  const {result} = await installWith({controller})
  assert.match(result.weakNotice, /^SBS has a weak signal, so its 4 channels were skipped\./)
})

test('a repair without internet says on its last screen that the packages were not updated', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_OFFLINE: '1'}})
  const {result} = await controller.run({...SERVICE_BOX, action: 'repair'})
  assert.match(result.packagesNotice, /^The recorder packages on the box were not updated/)
})

test('the pairing code from the install waits for the answer from the window', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const core = {...fake, install: async (args) => {
    await args.ui.ask('Type the code from the TV: ')
    return fake.install(args)
  }}
  const {controller, events} = makeController({core})
  const running = installWith({controller})
  await waitFor(() => events.find(({type}) => type === 'prompt'))
  const prompt = events.find(({type}) => type === 'prompt')
  assert.equal(prompt.kind, 'text')
  assert.equal((await controller.run({host: '192.0.2.40', action: 'install'})).error.message,
    'The installer is already working on a box.')
  controller.answerPrompt({id: prompt.id, answer: '123456'})
  assert.ok((await running).result)
})

const BOX = {host: '192.0.2.52', mac: '02:00:00:00:00:52'}

const makeUninstaller = ({follow, uninstall, probe, env} = {}) => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', ...env}})
  const calls = {uninstall: [], follow: [], cleaned: [], connected: []}
  const core = {...fake, ...(probe && {probeHost: probe}),
    install: () => assert.fail('it installed'),
    connectToBox: async ({host, ui}) => calls.connected.push({host, interactive: ui.interactive()}),
    uninstall: async (args) => {
      calls.uninstall.push(args.options)
      await args.connect({host: args.host})
      return uninstall ? uninstall(args) : fake.uninstall(args)
    },
    followUninstall: async (args) => {
      calls.follow.push(args)
      return follow ? follow(args) : fake.followUninstall(args)
    },
    cleanUpComputer: async (args) => {
      calls.cleaned.push(args)
      return fake.cleanUpComputer(args)
    }}
  return {...makeController({core}), calls}
}

test('uninstall passes the keep choice, connects with the GUI and follows the box to the end',
  async () => {
    const {controller, events, calls} = makeUninstaller()
    const {result} = await controller.run({...BOX, action: 'uninstall', keep: true})
    assert.deepEqual([result.outcome, result.level], ['fetch', 'a'])
    assert.deepEqual(result.computer, {loginDeleted: true, artDeleted: true, settingsKept: true})
    assert.deepEqual(phaseStatuses(events), Array(5).fill('done'))
    assert.ok(events.some(({type, text}) => type === 'detail' && /Fetch recordings/.test(text)))
    assert.equal((await controller.run({...BOX, action: 'uninstall', keep: false})).result.level, 'b')
    assert.deepEqual(calls.uninstall, [{keepRecordings: true}, {deleteRecordings: true}])
    assert.deepEqual(calls.connected[0], {host: BOX.host, interactive: true})
  })

test('the login goes only with the proof of the follower, and only for that box', async () => {
  const {controller, calls} = makeUninstaller()
  await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.deepEqual(calls.cleaned, [{mac: BOX.mac, proof: {mac: BOX.mac, by: 'cable'}}])
  for (const outcome of ['silent', 'stopped', 'freetvbox']) {
    const other = makeUninstaller({follow: async () => ({outcome, level: 'a'})})
    const reply = await other.controller.run({...BOX, action: 'uninstall', keep: true})
    assert.equal(reply.error ? 'freetvbox' : reply.result.outcome, outcome)
    assert.deepEqual(other.calls.cleaned, [])
  }
})

test('a login that cannot be deleted is told, and the uninstall still ends well', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const {controller} = makeController({core: {...fake,
    cleanUpComputer: async () => { throw new Error('read only') }}})
  const {result} = await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.deepEqual([result.outcome, result.computer.loginDeleted], ['fetch', false])
})

const failureWith = (code) => Object.assign(new Error('Something happened.'), {code, advice: 'Look.'})

test('a connection that drops as the uninstall starts is followed, not called a failure', async () => {
  const {controller, calls} = makeUninstaller({
    uninstall: async () => { throw failureWith('uninstall-lost') }})
  const {result} = await controller.run({...BOX, action: 'uninstall', keep: false})
  assert.deepEqual([result.outcome, result.level], ['fetch', 'b'])
  assert.equal(calls.follow[0].mac, BOX.mac)
  assert.equal(calls.follow[0].isSetToFetch, undefined)
})

test('a box that did not restart is followed at the next try', async () => {
  const {controller, calls} = makeUninstaller({
    uninstall: async () => { throw failureWith('uninstall-not-restarted') }})
  const reply = await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.deepEqual([reply.retry, calls.follow.length], ['follow', 0])
})

test('Check again runs the same proof with less patience', async () => {
  const {controller, calls} = makeUninstaller({follow: async () => ({outcome: 'silent'})})
  const {result} = await controller.run({...BOX, action: 'follow', level: 'a', checkAgain: true})
  assert.deepEqual(result, {level: 'a', outcome: 'silent'})
  assert.deepEqual([calls.follow[0].noReplyMs, calls.follow[0].wasAway], [150000, true])
  assert.deepEqual([calls.uninstall, calls.cleaned], [[], []])
})

test('an action that the installer does not have never installs', async () => {
  const {controller, calls} = makeUninstaller()
  for (const action of ['remove', '', undefined, 'constructor']) {
    assert.match((await controller.run({...BOX, action})).error.message, /does not have that action/)
  }
  assert.deepEqual(calls.uninstall, [])
})

test('bring in takes only what is ticked, from the sources that were shown', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_KEPT: '1'}})
  const {facts} = await controller.readFacts(BOX)
  assert.equal(facts.summary, 'Still on the hard drive: 12 Freetvbox recordings, settings from ' +
    'your last install, 32 Fetch recordings and your Fetch settings.')
  const {result} = await controller.run({...BOX, action: 'bring-in',
    answers: {source: 'fresh', 'restore-recordings': true, 'import-recordings': false}})
  assert.deepEqual(result.across.cameBack, ['12 Freetvbox recordings.'])
  assert.equal(result.across.onDrive.length, 3)
  assert.match(result.across.later, /“Bring in recordings or settings”\.$/)
  assert.deepEqual(phaseStatuses(events), ['done', 'done', 'done'])
})

test('choices for an install never start a bring-in, and the other way round', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_KEPT: '1'}})
  const answers = {source: 'fresh', 'restore-recordings': true}
  await controller.readFacts(BOX)
  assert.match((await controller.run({...BOX, action: 'install', answers})).error.message, /your choices/)
  await controller.checkBox(SERVICE_BOX)
  assert.match((await controller.run({...SERVICE_BOX, action: 'bring-in', answers})).error.message,
    /your choices/)
})

test('what is left is deleted only after a yes', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_KEPT: '1'}})
  const ask = async (answer) => {
    const running = controller.deleteKept(BOX)
    await waitFor(() => events.some(({type}) => type === 'prompt'))
    const {id, title, yesLabel} = events.pop()
    assert.match(title, /^Delete what was kept on 21 December 2026/)
    assert.equal(yesLabel, 'Delete')
    controller.answerPrompt({id, answer})
    return running
  }
  await controller.readFacts(BOX)
  assert.deepEqual(await ask(false), {cancelled: true})
  assert.deepEqual(await ask(true), {deleted: true})
  assert.equal((await controller.readFacts(BOX)).facts.sources.lastInstall, null)
  assert.deepEqual(await controller.deleteKept(BOX), {cancelled: true})
})

test('a new computer shows no question before a choice, then asks for the code', async () => {
  const {controller, events} = makeController({env: {FREETVBOX_FAKE_NEW_COMPUTER: '1'}})
  assert.equal((await controller.readFacts(BOX)).facts.signedIn, false)
  assert.deepEqual(events, [])
  const asking = controller.readFacts({...BOX, mayAsk: true})
  await waitFor(() => events.find(({type}) => type === 'prompt'))
  controller.answerPrompt({id: events[0].id, answer: '123456'})
  assert.equal((await asking).facts.sources.fetch.recordings, 32)
})

test('a saved box that is back on Fetch loses its login, with proof only', async () => {
  const {controller, calls} = makeUninstaller({env: {FREETVBOX_FAKE_RETURNED: '1'}})
  assert.deepEqual(await controller.cleanUpReturned({macs: []}), {cleaned: 1})
  assert.deepEqual(calls.cleaned, [{mac: BOX.mac, proof: {mac: BOX.mac, by: 'wifi'}}])
  const none = makeUninstaller()
  assert.deepEqual(await none.controller.cleanUpReturned(), {cleaned: 0})
  assert.deepEqual(none.calls.cleaned, [])
})

test('a box that asks for a login of another computer is never ready to install', () => {
  const view = (found) => boxView({found: {host: 'h', kind: 'service-mode', ...found},
    appVersion: '0.108.0'})
  const locked = view({locked: true, banner: 'freetvbox-21d4 login:'})
  assert.deepEqual([locked.kind, locked.action], ['locked', 'locked'])
  assert.equal(view({banner: 'fetch login:'}).action, 'install')
})

test('a stopped uninstall is labelled in the search and for a typed address', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_UNINSTALL: 'stopped'}})
  const {boxes} = await controller.findBoxes()
  assert.deepEqual(boxes.map(({kind, action, uninstall}) => [kind, action, uninstall]),
    [['unfinished', 'finish', 'stopped'], ['installed', 'update', null]])
  assert.equal((await controller.connect({address: '192.0.2.44'})).box.kind, 'unfinished')
})

test('a stopped uninstall finishes with no question, and never installs', async () => {
  const {controller, events, calls} = makeUninstaller()
  const {result} = await controller.run({host: '192.0.2.40', mac: null, action: 'finish', level: 'b'})
  assert.deepEqual([result.outcome, result.level], ['fetch', 'b'])
  assert.deepEqual(calls.uninstall, [{finish: true, askToFinish: false, deleteRecordings: true}])
  assert.equal(calls.follow[0].isSetToFetch, true)
  assert.equal(events.filter(({type}) => type === 'prompt').length, 0)
  assert.deepEqual(phaseStatuses(events), ['done', 'done', 'done'])
})

test('a finish asks first when the window could not say what happens to the recordings', async () => {
  const {controller, events, calls} = makeUninstaller()
  const running = controller.run({host: '192.0.2.40', action: 'finish'})
  await waitFor(() => events.find(({type}) => type === 'prompt'))
  const prompt = events.find(({type}) => type === 'prompt')
  assert.match(prompt.detail, /It deletes your Freetvbox recordings for good\./)
  controller.answerPrompt({id: prompt.id, answer: false})
  assert.deepEqual(await running, {cancelled: true})
  assert.deepEqual([calls.follow, calls.cleaned], [[], []])
})

test('an uninstall that ends in Service Mode keeps the login', async () => {
  const {controller, calls} = makeUninstaller({
    uninstall: async () => ({mac: BOX.mac, level: 'c', finished: true})})
  const {result} = await controller.run({host: '192.0.2.40', action: 'finish'})
  assert.equal(result.outcome, 'service-mode')
  assert.deepEqual([calls.follow, calls.cleaned], [[], []])
})

test('Service Mode is told only when the finish was confirmed', async () => {
  const {controller, calls} = makeUninstaller({
    uninstall: async () => { throw failureWith('uninstall-lost') }})
  const {result} = await controller.run({host: '192.0.2.40', action: 'finish', level: 'c'})
  assert.equal(result.outcome, 'silent')
  assert.deepEqual([calls.follow, calls.cleaned], [[], []])
})

test('an address that another box took stops every action before it starts', async () => {
  const other = {host: BOX.host, kind: 'installed', mac: '02:00:00:00:00:99', version: '0.104.0'}
  const started = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const start = (name) => async () => { started.push(name) }
  const {controller} = makeController({core: {...fake, probeHost: async () => other,
    findBoxAgain: async () => null, install: start('install'), uninstall: start('uninstall'),
    bringInOnBox: start('bring-in')}})
  for (const action of ['uninstall', 'repair', 'update', 'bring-in']) {
    const {error} = await controller.run({...BOX, action, keep: false})
    assert.match(error.message, /Another box has this address now\./)
  }
  assert.deepEqual(started, [])
})

test('the core gets the MAC address of the box on the screen, and the first choice', async () => {
  const seen = []
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const note = (name) => (args) => {
    seen.push([name, args.mac])
    return fake[name](args)
  }
  const {controller} = makeController({core: {...fake, install: note('install'),
    uninstall: note('uninstall'), bringInOnBox: note('bringInOnBox')}})
  await controller.readFacts(BOX)
  for (const action of ['repair', 'bring-in', 'uninstall', 'finish']) {
    await controller.run({...BOX, action, keep: true, level: 'a', answers: {source: 'fresh'}})
  }
  assert.deepEqual(seen, [['install', BOX.mac], ['bringInOnBox', BOX.mac],
    ['uninstall', BOX.mac], ['uninstall', BOX.mac]])
})

test('a box with a newer Freetvbox is not uninstalled', async () => {
  const newer = {...BOX, kind: 'installed', version: '0.109.0'}
  const {controller, calls} = makeUninstaller({probe: async () => newer})
  const {error} = await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.match(error.message, /newer Freetvbox/)
  assert.match(error.advice, /Download the newest installer/)
  assert.deepEqual(calls.uninstall, [])
})

test('a version above the newest release is another version, and it can be uninstalled', async () => {
  const other = {...BOX, kind: 'installed', version: '2.0.0'}
  const {controller, calls} = makeUninstaller({probe: async () => other,
    env: {FREETVBOX_FAKE_NEWEST: '0.109.0'}})
  await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.equal(calls.uninstall.length, 1)
})

test('Stop waiting ends the wait and keeps the login', async () => {
  const {controller, calls} = makeUninstaller({env: {FREETVBOX_FAKE_OUTCOMES: 'endless'}})
  const running = controller.run({...BOX, action: 'uninstall', keep: true})
  await waitFor(() => calls.follow.length)
  controller.stopWaiting()
  const {result} = await running
  assert.deepEqual([result.outcome, result.isWaitStopped], ['silent', true])
  assert.deepEqual(calls.cleaned, [])
})

test('files that the box left behind reach the last screen', async () => {
  const stay = async (finished, seen) => {
    const {controller} = makeUninstaller({
      uninstall: async () => ({mac: BOX.mac, level: 'b', finished: true, ...finished}),
      follow: async () => ({outcome: 'fetch', by: 'cable', proof: {mac: BOX.mac, by: 'cable'}, ...seen})})
    return (await controller.run({...BOX, action: 'finish', level: 'b'})).result.filesStay
  }
  assert.equal(await stay({filesStay: true}, {}), true)
  assert.equal(await stay({}, {filesStay: true}), true)
  assert.equal(await stay({}, {}), null)
})

test('an uninstall that stops tells the reason of the box', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_OUTCOMES: 'stopped'}})
  const {result} = await controller.run({...BOX, action: 'uninstall', keep: true})
  assert.deepEqual([result.outcome, result.reason], ['stopped', 'A Fetch recording is missing.'])
})

test('the details for a bug report hide passwords', async (t) => {
  const {runLog} = makeRunLog(t)
  const core = {...createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}}),
    install: async ({ui}) => {
      ui.info('wifi password=hunter2')
      throw new Error('Stopped on purpose.')
    }}
  const {controller, copied} = makeController({core, runLog})
  await installWith({controller})
  controller.details()
  assert.doesNotMatch(copied[0], /hunter2/)
  assert.match(copied[0], /^Log file: .*-app\.log\nMightyBox Installer 0\.108\.0\nComputer: /)
})

test('versions compare part by part', () => {
  assert.equal(compareVersions('0.104.0', '0.108.0'), -1)
  assert.equal(compareVersions('0.108.0', '0.108.0'), 0)
  assert.equal(compareVersions('0.110.0', '0.108.0'), 1)
  assert.equal(compareVersions('1.0', '0.999.9'), 1)
})

test('an installed box reads Update, Repair, or newer by version', () => {
  const action = (version) => boxView({found: {host: 'h', kind: 'installed', version},
    appVersion: '0.108.0'}).action
  assert.deepEqual(['0.104.0', '0.108.0', '0.109.0', undefined].map(action),
    ['update', 'repair', 'newer', 'update'])
})

test('a box with another version of Freetvbox gets the install, not the newest installer', () => {
  const view = (version, newest) => {
    const {action, isAnotherVersion = false} = boxView({appVersion: '0.108.0', newest,
      found: {host: 'h', kind: 'installed', version}})
    return [action, isAnotherVersion]
  }
  assert.deepEqual(view('0.108.0-custom'), ['update', true])
  assert.deepEqual(view('2.0.0-custom'), ['update', true])
  assert.deepEqual(view('2.0.0', '0.109.0'), ['update', true])
  assert.deepEqual(view('0.109.0', '0.109.0'), ['newer', false])
  assert.deepEqual(view('0.109.0', null), ['newer', false])
  assert.deepEqual(view('0.104.0', '0.109.0'), ['update', false])
})

const waitFor = async (check) => {
  for (let attempt = 0; attempt < 200; attempt++) {
    if (check()) return
    await new Promise((resolve) => setTimeout(resolve, 5))
  }
  throw new Error('Timed out waiting')
}

test('Done learns from the box that no remote is set up yet', async () => {
  const {controller} = makeController({env: {FREETVBOX_FAKE_REMOTE_SETUP: '1'}})
  const {result} = await installWith({controller})
  assert.equal(result.remoteLearnt, false)
})

test('the copied details keep the web app address that Done no longer shows', async () => {
  const {controller, copied} = makeController()
  await installWith({controller})
  controller.details({hasResult: true})
  assert.match(copied[0], /Web app: http:\/\/192\.0\.2\.41\//)
})

const makeDriveController = (env = {}) => makeController({env: {FREETVBOX_FAKE_DRIVE: 'empty', ...env}})
const DRIVE_BOX = {host: '192.0.2.40', mac: '02:00:00:00:00:40'}

test('an empty hard drive gets its own screen before Confirm, then the normal check', async () => {
  const {controller, events} = makeDriveController()
  const {drive, facts} = await controller.checkBox({host: DRIVE_BOX.host})
  assert.equal(facts, undefined)
  assert.deepEqual(drive, {mac: DRIVE_BOX.mac, name: 'WDC WD10EURX-63U, 1 TB', isBig: false,
    isUnfinished: false})
  assert.match(events[0].text, /^Reading the hard drive to see if anything is on it/)
  const {result} = await controller.run({...DRIVE_BOX, action: 'drive'})
  assert.deepEqual(result, {freeGb: 931.5})
  assert.deepEqual(phaseStatuses(events), ['done', 'done', 'done'])
  assert.equal((await controller.checkBox({host: DRIVE_BOX.host})).facts.freeGb, 812)
})

test('the set-up of a drive runs once for each check, and only for the checked box', async () => {
  const calls = []
  const core = {...createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_DRIVE: 'empty'}}),
    setUpDriveInBox: async ({drive}) => (calls.push(drive.sectors), {freeGb: 1})}
  const {controller} = makeController({core})
  const run = (box) => controller.run({...DRIVE_BOX, ...box, action: 'drive'})
  assert.equal((await run()).error.message, 'The hard drive was not checked yet.')
  await controller.checkBox({host: DRIVE_BOX.host})
  assert.equal((await run({mac: '02:00:00:00:00:99'})).error.message, 'The hard drive was not checked yet.')
  assert.deepEqual((await run()).result, {freeGb: 1})
  assert.equal((await run()).error.message, 'The hard drive was not checked yet.')
  assert.deepEqual(calls, ['1953525168'])
})

test('a used drive is erased only with the word from its own screen', async () => {
  for (const [kind, word, wrong] of [['used', 'erase', 'erase anyway'], ['used-fetch', 'erase anyway', 'erase']]) {
    const {controller, events} = makeDriveController({FREETVBOX_FAKE_DRIVE: kind})
    const check = async () => (await controller.checkBox({host: DRIVE_BOX.host})).drive
    const run = (typed) => controller.run({...DRIVE_BOX, action: 'erase-drive', typed})
    assert.equal((await check()).erase.word, word)
    for (const typed of [undefined, wrong]) {
      assert.ok((await run(typed)).error)
      await check()
    }
    events.length = 0
    assert.deepEqual((await run(word)).result, {freeGb: 931.5})
    assert.deepEqual(phaseStatuses(events), ['done', 'done', 'done', 'done'])
  }
})

test('a drive that may hold recordings has no erase, only a way to the guide', async () => {
  const {controller} = makeDriveController({FREETVBOX_FAKE_DRIVE: 'keep'})
  const {error, drive} = await controller.checkBox({host: DRIVE_BOX.host})
  assert.equal(drive, undefined)
  assert.match(error.message, /^There may be Fetch or Freetvbox recordings on this hard drive/)
  assert.deepEqual([error.hasGuide, error.hasDiscussion], [true, true])
  assert.equal(error.boxProblem, 'Can’t use this hard drive')
  assert.doesNotMatch(error.advice, /https:/)
})

test('what a restore left out goes to the last page', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_KEPT: '1'}})
  const {controller} = makeController({core: {...fake, install: async (args) => {
    const done = await fake.install(args)
    return {...done, across: {...done.across, kept: {...done.across.kept,
      missing: {series: ['Harbour Patrol']}}}}
  }}})
  const {result} = await installWith({controller, answers: LAST_INSTALL})
  assert.equal(result.across.missing.length, 1)
  assert.match(result.across.missing[0].text, /Harbour Patrol/)
})

const cancelAt = async (stage) => {
  const calls = []
  const never = new Promise(() => {})
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const card = {id: 'en0', name: 'en0', isMain: true}
  const {controller, events} = makeController({core: {...fake, reachBox: (args) => reachBox({...args,
    answerMs: 0, probe: async () => null, cards: async () => [card], macsNear: async () => ['x'],
    interfaces: () => ({en0: [{family: 'IPv4', address: '192.0.2.10', netmask: '255.255.255.0'}]}),
    note: {write: async () => {}, forget: async () => {}, current: async () => null, keep: async () => {}},
    addAddress: async ({stopped}) => {
      calls.push('add')
      if (stage === 'password') await stopped
      return {release: async () => { calls.push('remove'); return true }}
    }, ...(stage === 'move' && {probe: async ({host}) => (calls.length && {host}), giveAddress: () => never})})}})
  const reaching = controller.reach({address: '10.1.2.3'})
  const until = async (check) => { while (!check()) await new Promise((resolve) => setTimeout(resolve, 1)) }
  await until(() => events.length)
  if (stage !== 'question') {
    controller.answerPrompt({id: events[0].id, answer: true})
    await until(() => (stage === 'password' ? calls.length : events.length > 2))
  }
  controller.cancelReach()
  const reply = await reaching
  assert.equal(reply.error, 'not-reached')
  assert.match(reply.failure.advice, /Click Connect to try again\./)
  return {calls, message: reply.failure.message}
}

test('Cancel stops the connection at each stage, and the second address goes', async () => {
  assert.deepEqual(await cancelAt('question'), {calls: [], message: 'You cancelled, so nothing was changed on this computer.'})
  assert.deepEqual(await cancelAt('password'), {calls: ['add'], message: 'You cancelled, so nothing was changed on this computer.'})
  assert.deepEqual(await cancelAt('move'), {calls: ['add', 'remove'],
    message: 'You cancelled the connection. The network change is undone.'})
})

test('a failed search or connect is in the log of the run and offers it, a cancel does not', async (t) => {
  const cancelled = Object.assign(new Error('x'), {code: 'cancelled', advice: 'y'})
  const failed = Object.assign(new Error('x'), {code: 'hidden-no-reply', advice: 'y'})
  const failWith = (error) => async ({trace}) => { trace('a line of the search'); throw error }
  const {runLog, files} = makeRunLog(t)
  const hasLogAfter = async (error) => {
    const {controller} = makeController({runLog,
      core: {findHiddenBoxes: failWith(error), reachBox: failWith(error)}})
    return [(await controller.findHidden()).hasLog, (await controller.reach({address: '10.1.2.3'})).hasLog]
  }
  assert.deepEqual(await hasLogAfter(failed), [true, true])
  assert.deepEqual(await hasLogAfter(cancelled), [false, false])
  assert.equal(files().length, 1)
  assert.equal(files()[0].match(/a line of the search\n.*(search|connect) ended after/g).length, 4)
  assert.doesNotMatch(files()[0], /10\.1\.2\.3/)
})

test('a run has its search, its check, the choices, each step and its end', async (t) => {
  const {runLog, files} = makeRunLog(t)
  const {controller} = makeController({runLog})
  await controller.findBoxes()
  await installWith({controller})
  assert.match(files()[0], /search of this network: service-mode, installed\n/)
  assert.match(files()[0], /install started\n.*choices: source fresh/)
  assert.match(files()[0], /✓ Restart the box/)
  assert.match(files()[0], /Result: install: finished\. Total time: /)
  assert.doesNotMatch(files()[0], /192\.0\.2\./)
  await controller.findBoxes()
  assert.equal(files().length, 2)
})

test('a second check of the same box waits for the first one', async () => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0'}})
  const checked = []
  const {controller} = makeController({core: {...fake, check: (args) => {
    checked.push(args.host)
    return fake.check(args)
  }}})
  const [first, second] = await Promise.all([1, 2].map(() => controller.checkBox({host: '192.0.2.40'})))
  assert.equal(first, second)
  await controller.checkBox({host: '192.0.2.40'})
  assert.deepEqual(checked, ['192.0.2.40', '192.0.2.40'])
})
