import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {uninstall, screenFits, levelOfAnswer, SCREEN_COPY, UNINSTALL_SCRIPT, finishQuestion,
  PUT_BACK_QUESTION, followRunCommand, runSteps, startAndFollow}
  from '../src/uninstall.js'
import {STOCK, INSTALLED} from './uninstall-fixtures.js'

const PROGRAM = Buffer.alloc(3000)
const KEPT_TEXT = 'freetvbox-kept-settings 1\nfile settings.conf\n|clock=12\nend'

const MAC = '00:11:22:33:44:55'
const RUNNING = {mac: MAC, installed: true, bootSetting: INSTALLED, original: STOCK, status: '',
  requestAnswer: null, stateEnd: 'state complete', summaryCode: 0}

const SUMMARY = 'fetch_recordings=2\nfetch_bytes=9\nset_aside=0\nset_aside_bytes=0\n' +
  'freetvbox_recordings=14\nfreetvbox_bytes=9\nkept_recordings=1\n'

const fakeShell = ({bootFilesReady = false, requestCode = 0, freeKb = 100000, ...facts} = {}) => {
  const log = []
  const box = {...RUNNING, ...facts}
  return {
    log,
    run: async (command) => {
      log.push(`run ${command}`)
      if (command.startsWith('home=')) {
        return {code: 0, output: `mac ${box.mac}\n${box.installed ? 'installed yes\n' : ''}${box.status}\n` +
          `${box.stateEnd}`}
      }
      if (command.startsWith('strings ')) return {code: 0, output: `MEMCONFIG=${box.bootSetting}`}
      if (command.startsWith('cat /root/freetvbox/memconfig.original')) {
        return {code: 0, output: box.original}
      }
      if (command.includes('cat /sys/class/net/eth0/address')) {
        return {code: 0, output: [box.mac, '', '', '', '', '', box.installed ? 'installed' : 'absent',
          '', '', ''].join('@@')}
      }
      if (command.includes(' summary ')) {
        return {code: box.summaryCode, output: box.summary ?? SUMMARY}
      }
      if (command.includes(' request ') && box.requestAnswer) return box.requestAnswer()
      if (command.includes(' run --finish')) {
        box.finished = await box.finishAnswer?.() ?? {code: 0, output: ''}
        return {code: 0, output: ''}
      }
      if (command === followRunCommand()) {
        return {code: 0, output: `RUN_PID 7\n${box.finished.output}\nRUN_ENDED ${box.finished.code}`}
      }
      if (command.startsWith('grep -q uninstall_boot')) return {code: bootFilesReady ? 0 : 1, output: ''}
      if (command.startsWith('df -P -k')) return {code: 0, output: String(freeKb)}
      if (command.includes(' request ')) {
        return {code: requestCode, output: requestCode ? 'REFUSED busy' : 'plan_id=20261217100000'}
      }
      if (command.includes(' export -')) return {code: 0, output: KEPT_TEXT}
      if (command.includes('ls -1 ')) return {code: 0, output: '20261201000000\n'}
      return {code: 0, output: ''}
    },
    upload: async ({path, data}) => {
      log.push(`upload ${path}`)
      if (path.endsWith('memconfig.original')) box.original = data.toString()
    },
    write: async (text) => { log.push(`write ${text}`) },
    close: () => {},
  }
}

const quietUi = () => ({
  step: async (label, action) => action(), ask: async () => 'uninstall', confirm: async () => true,
  title: () => {}, table: () => {}, line: () => {}, info: () => {}, warn: () => {},
})

const run = (shell, options = {deleteRecordings: true}, {ui = quietUi(), saveCopy,
  dropCopies = async () => [], loadState = async () => null, connect = async () => shell,
  saveState = async () => {}} = {}) =>
  uninstall({host: 'box', ui, options, saveCopy, dropCopies, loadState, connect, saveState,
  readPayload: async () => ({copy: {}, home: {'uninstall.sh': Buffer.from('x'), 'boot.sh': Buffer.from('y')},
    data: {freetvboxd: PROGRAM}})})

test('the request and the restart run as one command, after the screen upload', async () => {
  const shell = fakeShell()
  await run(shell)
  const request = shell.log.findIndex((line) => line.includes(`${UNINSTALL_SCRIPT} request b`))
  const screen = shell.log.indexOf(`upload ${SCREEN_COPY}`)
  assert.ok(screen >= 0 && screen < request)
  assert.match(shell.log[request], /request b 2>&1 && if \[ -f .*update\.sh clean-reboot/)
  assert.equal(request, shell.log.length - 1)
})

test('a refused request removes the uploaded screen', async () => {
  const shell = fakeShell({requestCode: 5})
  await assert.rejects(run(shell), /busy/)
  assert.equal(shell.log.at(-1), `run rm -f ${SCREEN_COPY}`)
})

test('boot files with the uninstall branch are not uploaded again', async () => {
  const ready = fakeShell({bootFilesReady: true})
  await run(ready)
  assert.ok(!ready.log.some((line) => line.endsWith('/boot.sh')))
  assert.ok(!ready.log.some((line) => line.includes('boot.sh.good.new')))
  const old = fakeShell()
  await run(old)
  assert.ok(old.log.includes('upload /root/freetvbox/boot.sh'))
})

test('the screen is skipped when /root lacks twice its size plus 64 KB', async () => {
  assert.equal(screenFits({freeKb: 70, bytes: 3000}), true)
  assert.equal(screenFits({freeKb: 69, bytes: 3000}), false)
  const shell = fakeShell({freeKb: 10})
  await run(shell)
  assert.ok(!shell.log.includes(`upload ${SCREEN_COPY}`))
})

test('--cancel runs the box cancel and reports a started uninstall', async () => {
  const shell = fakeShell()
  assert.deepEqual(await run(shell, {cancel: true}), {cancelledRequest: true})
  assert.ok(shell.log.includes(`run sh ${UNINSTALL_SCRIPT} cancel 2>&1`))
  const started = fakeShell()
  started.run = async () => ({code: 4, output: 'REFUSED The uninstall has started'})
  await assert.rejects(run(started, {cancel: true}), /has started/)
})

test('yes keeps the settings: the export runs before the request and the copy gets the plan id',
  async () => {
    const shell = fakeShell()
    const saved = []
    const result = await run(shell, {keepRecordings: true},
      {saveCopy: async (copy) => saved.push(copy) && '/copy'})
    assert.equal(result.level, 'a')
    const exported = shell.log.findIndex((line) => line.includes(`${UNINSTALL_SCRIPT} export -`))
    const request = shell.log.findIndex((line) => line.includes(`${UNINSTALL_SCRIPT} request a`))
    assert.ok(exported >= 0 && exported < request)
    assert.ok(shell.log.findIndex((line) => line.includes('ls -1 ')) < request)
    assert.equal(request, shell.log.length - 1)
    assert.deepEqual(saved, [{mac: MAC, id: '20261217100000', text: KEPT_TEXT}])
  })

test('no deletes without an export, and no answer and no flag stops before any change', async () => {
  const shell = fakeShell()
  await run(shell, {deleteRecordings: true})
  assert.ok(!shell.log.some((line) => line.includes(' export ')))
  const unanswered = fakeShell()
  await assert.rejects(run(unanswered, {}), (error) => /--delete-recordings/.test(error.advice))
  assert.ok(!unanswered.log.some((line) => line.includes(' request ')))
})

test('delete drops every computer copy, keep drops only copies with no set on the box, and so does cancel',
  async () => {
    const drops = []
    const dropCopies = async (drop) => drops.push(drop)
    await run(fakeShell(), {deleteRecordings: true}, {dropCopies})
    await run(fakeShell(), {keepRecordings: true}, {dropCopies, saveCopy: async () => null})
    await run(fakeShell(), {cancel: true}, {dropCopies})
    assert.deepEqual(drops, [{mac: MAC, keep: [], includeConfirmed: true},
      {mac: MAC, keep: ['20261201000000']},
      {mac: MAC, keep: ['20261201000000']}])
  })

test('the question takes k or d and asks again on anything else', async () => {
  const answers = ['maybe', 'd']
  const ui = {...quietUi(), interactive: () => true, ask: async (question) =>
    question.startsWith('Type k or d') ? answers.shift() : 'uninstall'}
  const shell = fakeShell()
  const result = await run(shell, {}, {ui})
  assert.equal(result.level, 'b')
  assert.deepEqual(answers, [])
  assert.equal(levelOfAnswer('K'), 'a')
  assert.equal(levelOfAnswer('delete'), 'b')
  assert.equal(levelOfAnswer('y'), null)
  assert.equal(levelOfAnswer(''), null)
})

const answering = ({confirms = true, typed = 'uninstall', ...more} = {}) => {
  const asked = []
  return {...quietUi(), asked, interactive: () => true, canAnswer: () => true,
    ask: async (question) => { asked.push(question); return typed },
    confirm: async (question) => { asked.push(question); return confirms }, ...more}
}

const stoppedWith = (promise) => promise.then(() => assert.fail('it did not stop'),
  (error) => ({message: error.cause?.message ?? error.message, advice: error.advice ?? ''}))

test('no terminal and no --yes stops with a failure before the box is reached', async () => {
  const ui = {...quietUi(), interactive: () => false, canAnswer: () => false, ask: async () => null,
    confirm: async () => false}
  const failure = await stoppedWith(run(fakeShell(), {deleteRecordings: true},
    {ui, connect: () => assert.fail('it connected')}))
  assert.match(failure.message, /needs an answer.*Nothing was changed/)
  assert.match(failure.advice, /--yes/)
})

test('--yes with a level answers every question', async () => {
  const ui = {...quietUi(), interactive: () => false, canAnswer: () => true, ask: async () => null}
  assert.equal((await run(fakeShell(), {deleteRecordings: true}, {ui})).level, 'b')
})

test('a connection that drops as the request runs never says that nothing was deleted', async () => {
  const dropped = [() => ({code: 255, output: '', error: new Error('closed')}),
    () => { throw new Error('Timed out') }]
  for (const requestAnswer of dropped) {
    const shell = fakeShell({requestAnswer: async () => requestAnswer()})
    const failure = await stoppedWith(run(shell))
    assert.match(failure.message, /connection dropped as the uninstall started/)
    assert.match(failure.advice, /^Look at the TV/)
    assert.doesNotMatch(failure.message + failure.advice, /Nothing was deleted/)
    assert.ok(!shell.log.includes(`run rm -f ${SCREEN_COPY}`))
  }
})

test('a connection that drops after the box took the request counts as started', async () => {
  const shell = fakeShell({requestAnswer: async () => ({code: 255, output: 'plan_id=20261217100000'})})
  assert.equal((await run(shell)).level, 'b')
})

test('a request with no restart says how to restart the box', async () => {
  const shell = fakeShell({requestAnswer: async () => ({code: 1, output: 'plan_id=20261217100000'})})
  const failure = await stoppedWith(run(shell))
  assert.match(failure.message, /the box did not restart/)
  assert.match(failure.advice, /off and on at the wall/)
})

test('a box that gives no summary stops before the question', async () => {
  const ui = answering()
  const failure = await stoppedWith(run(fakeShell({summary: ''}), undefined, {ui}))
  assert.match(failure.message, /did not arrive complete/)
  assert.deepEqual(ui.asked, [])
})

test('a disk problem on the computer after the request does not report a failed uninstall', async () => {
  const warnings = []
  const ui = answering({warn: (text) => warnings.push(text)})
  const result = await run(fakeShell(), {deleteRecordings: true}, {ui,
    saveState: async () => { throw new Error('ENOSPC') }})
  assert.equal(result.level, 'b')
  assert.match(warnings[0], /ENOSPC/)
})

test('a box in Service Mode without Freetvbox is told apart', async () => {
  const shell = fakeShell({installed: false})
  const failure = await stoppedWith(run(shell))
  assert.deepEqual(failure, {message: 'Freetvbox is not installed on this box.',
    advice: 'Nothing was changed.'})
  assert.ok(!shell.log.some((line) => line.startsWith('upload ')))
})

test('no answer at the address gives uninstall advice, not install advice', async () => {
  const connect = async () => {
    throw Object.assign(new Error('refused'), {code: 'connect', advice: 'Service Mode'})
  }
  const failure = await stoppedWith(run(fakeShell(), undefined, {connect}))
  assert.match(failure.message, /No Freetvbox box answered at box/)
  assert.match(failure.advice, /Uninstall stopped/)
  assert.doesNotMatch(failure.advice, /Service Mode/)
})

test('a missing or damaged boot setting comes back from this computer after a question', async () => {
  for (const original of ['', 'damaged', 'vmalloc=1m bmem=2m']) {
    const ui = answering()
    const shell = fakeShell({original})
    const loadState = async () => ({originalMemconfig: STOCK})
    assert.equal((await run(shell, undefined, {ui, loadState})).level, 'b')
    assert.equal(ui.asked[0], PUT_BACK_QUESTION)
    assert.ok(shell.log.includes('upload /root/freetvbox/memconfig.original'))
  }
})

test('a boot setting that does not match the box is never written', async () => {
  for (const state of [null, {originalMemconfig: 'vmalloc=1m bmem=2m'},
    {originalMemconfig: INSTALLED}]) {
    const shell = fakeShell({original: ''})
    const failure = await stoppedWith(run(shell, undefined, {ui: answering(),
      loadState: async () => state}))
    assert.match(failure.message, /this computer has no copy that matches/)
    assert.match(failure.advice, /computer that installed Freetvbox/)
    assert.ok(!shell.log.some((line) => line.startsWith('upload ')))
  }
})

test('no to the boot setting question changes nothing', async () => {
  const shell = fakeShell({original: ''})
  await stoppedWith(run(shell, undefined, {ui: answering({confirms: false}),
    loadState: async () => ({originalMemconfig: STOCK})}))
  assert.ok(!shell.log.some((line) => line.startsWith('upload ')))
})

test('a box that no longer starts Freetvbox does not promise an uninstall', async () => {
  const failure = await stoppedWith(run(fakeShell({bootSetting: STOCK})))
  assert.match(failure.message, /does not start Freetvbox/)
})

const STOPPED_STATUS = 'requested b 1765000000\nstarted yes'

test('a second run offers to finish a stopped uninstall, with no option', async () => {
  const ui = answering()
  const shell = fakeShell({status: STOPPED_STATUS})
  assert.deepEqual(await run(shell, {}, {ui}), {finished: true, level: 'b', mac: MAC,
    filesStay: false})
  assert.deepEqual(ui.asked, [finishQuestion('b')])
  assert.ok(shell.log.some((line) => line.includes('run --finish')))
})

test('--finish asks nothing, and no leaves a stopped uninstall as it is', async () => {
  const ui = answering()
  assert.equal((await run(fakeShell({status: STOPPED_STATUS}), {finish: true}, {ui})).finished, true)
  assert.deepEqual(ui.asked, [])
  const shell = fakeShell({status: STOPPED_STATUS})
  assert.deepEqual(await run(shell, {}, {ui: answering({confirms: false})}), {cancelled: true})
  assert.ok(!shell.log.some((line) => line.includes('run --finish')))
})

test('a running or waiting uninstall is never started a second time', async () => {
  for (const options of [{deleteRecordings: true}, {finish: true}]) {
    const running = fakeShell({status: `${STOPPED_STATUS}\nlive yes`})
    assert.match((await stoppedWith(run(running, options))).message, /still running/)
    const waiting = fakeShell({status: 'requested b 1765000000\nstarted no'})
    assert.match((await stoppedWith(run(waiting, options))).advice, /off and on at the wall/)
    for (const shell of [running, waiting]) {
      assert.ok(!shell.log.some((line) => / (request|run) /.test(line.replace(/^run /, ''))))
    }
  }
})

test('a finish that stops shows the reason, and a dropped finish points at the TV', async () => {
  const stopped = fakeShell({status: STOPPED_STATUS, finishAnswer: () => ({code: 2,
    output: 'UNINSTALL_FAILED step=delete count=1 reason=The hard disk is full.\nlast line'})})
  assert.equal((await stoppedWith(run(stopped, {}, {ui: answering()}))).message,
    'The uninstall stopped: The hard disk is full.')
  const dropped = fakeShell({status: STOPPED_STATUS, finishAnswer: async () => {
    throw new Error('closed')
  }})
  assert.match((await stoppedWith(run(dropped, {}, {ui: answering()}))).advice, /^Look at the TV/)
})

const followed = (answers) => {
  const left = [...answers]
  return {run: async (command) => ({code: 0, output: command === followRunCommand() ? left.length > 1 ? left.shift() : left[0] : ''})}
}

test('the command line shows each stage once', async () => {
  const told = []
  const shell = followed(['RUN_PID 7\nRUN_STAGE Stage 1 of 9: checking', 'RUN_PID 7\nRUN_STAGE Stage 1 of 9: checking',
    'RUN_PID 7\nRUN_STAGE Stage 4 of 9: deleting', 'RUN_PID 7\nRUN_ENDED 0'])
  await runSteps({shell, ui: {...quietUi(), info: (text) => told.push(text)}, state: {phase: 'stopped', level: 'b', mac: MAC}})
  assert.deepEqual(told, ['Stage 1 of 9: checking', 'Stage 4 of 9: deleting'])
})

test('a run that takes too long is said to be running still, and only one that is gone to have stopped', async () => {
  const ask = (output) => startAndFollow({shell: followed([output]), command: 'x', onStage: () => {}, limitMs: 0})
  assert.equal((await ask('RUN_PID 7')).code, 'still-runs')
  assert.match((await ask('RUN_GONE\nRUN_PID 7')).output, /stopped part way/)
  const goneWith = (log) => {
    const file = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'run-log-')), 'log')
    fs.writeFileSync(file, log)
    return /RUN_GONE/.test(spawnSync('sh', ['-c', followRunCommand().replaceAll('/tmp/freetvbox-uninstall-run.log', file)
      .replaceAll('/proc/', `${file}-proc/`)],
      {encoding: 'utf8', env: {...process.env, FREETVBOX_TICK: '0'}}).stdout)
  }
  assert.equal(goneWith(`RUN_PID ${process.pid}\n`), false)
  assert.equal(goneWith('RUN_PID 99999999\n'), true)
  assert.equal(goneWith('sh: setsid: not found\n'), true)
})

test('leaving a question unanswered says that nothing was deleted', async () => {
  const ui = answering({ask: async () => {
    throw Object.assign(new Error('No answer was typed.'), {code: 'no-answer'})
  }})
  assert.match((await stoppedWith(run(fakeShell(), undefined, {ui}))).advice, /Nothing was deleted/)
})

test('a dry run on a stopped uninstall changes nothing', async () => {
  const shell = fakeShell({status: STOPPED_STATUS})
  assert.deepEqual(await run(shell, {dryRun: true}), {dryRun: true})
  assert.equal(shell.log.length, 1)
})

test('a dry run never tells an older box to wait for a restart that does nothing', async () => {
  const told = async (start) => {
    const lines = []
    await run(fakeShell({status: `running start ${start}\nrequested a 1765000000\nstarted no`}), {dryRun: true},
      {ui: {...quietUi(), info: (text) => lines.push(text)}})
    return lines.join(' ')
  }
  assert.match(await told('rw runlevel=4 HYBROAD_SECURE_BOOT'), /has not finished\. .*offers to finish it\.$/)
  assert.match(await told('rw runlevel=4 vmalloc=380m bmem=768m@1279m'), /waiting for this box to restart/)
})

test('a summary that was cut never shows a count that is missing', async () => {
  const cut = SUMMARY.slice(0, SUMMARY.indexOf('freetvbox_recordings'))
  const lost = SUMMARY.replace('kept_recordings=1\n', '')
  for (const facts of [{summary: cut}, {summary: lost}, {summaryCode: 255}]) {
    const ui = answering()
    const failure = await stoppedWith(run(fakeShell(facts), undefined, {ui}))
    assert.match(failure.message, /did not arrive complete/)
    assert.match(failure.advice, /Nothing was deleted/)
    assert.deepEqual(ui.asked, [])
  }
})

test('a cut state never counts as a box with no uninstall, or with a stopped one', async () => {
  for (const status of ['', 'requested b 1765000000\nstarted yes']) {
    const shell = fakeShell({status, stateEnd: ''})
    assert.match((await stoppedWith(run(shell))).message, /state of the box could not be read/)
    assert.equal(shell.log.length, 1)
  }
})

test('a stopped uninstall never changes the choice of the person in silence', async () => {
  const choices = [['b', {keepRecordings: true}, /deletes your Freetvbox recordings/],
    ['b', {serviceMode: true}, /deletes/], ['b', {finish: true, keepRecordings: true}, /deletes/],
    ['a', {deleteRecordings: true}, /keeps your Freetvbox recordings/]]
  for (const [level, options, words] of choices) {
    const shell = fakeShell({status: `requested ${level} 1765000000\nstarted yes`})
    const failure = await stoppedWith(run(shell, options, {ui: answering()}))
    assert.match(failure.message, words)
    assert.match(failure.message, /Nothing was changed/)
    assert.ok(!shell.log.some((line) => line.includes('run --finish')))
  }
})

test('the finish question and the waiting message say what happens to the recordings', async () => {
  for (const [level, words] of [['a', /keeps your/], ['b', /deletes your/], ['c', /Service Mode/]]) {
    const ui = answering()
    await run(fakeShell({status: `requested ${level} 1\nstarted yes`}), {}, {ui})
    assert.match(ui.asked[0], words)
    const waiting = fakeShell({status: `requested ${level} 1\nstarted no`})
    const failure = await stoppedWith(run(waiting, {}, {ui}))
    assert.match(failure.message, words)
    assert.match(failure.advice, /--cancel/)
  }
})

test('--yes with no choice does not finish an old Delete', async () => {
  const ui = {...quietUi(), interactive: () => false, canAnswer: () => true}
  const shell = fakeShell({status: STOPPED_STATUS})
  assert.match((await stoppedWith(run(shell, {}, {ui}))).advice, /--keep-recordings/)
  assert.ok(!shell.log.some((line) => line.includes('run --finish')))
  assert.equal((await run(shell, {deleteRecordings: true}, {ui})).finished, true)
})

test('the start is reported just before the request goes to the box', async () => {
  const shell = fakeShell()
  let linesBefore = null
  await uninstall({host: 'box', ui: quietUi(), options: {deleteRecordings: true},
    connect: async () => shell, dropCopies: async () => [], saveState: async () => {},
    onStart: () => { linesBefore = shell.log.length },
    readPayload: async () => ({copy: {}, home: {'uninstall.sh': '', 'boot.sh': ''}, data: {freetvboxd: PROGRAM}})})
  assert.match(shell.log[linesBefore], / request b /)
})

const OTHER_MAC = '00:11:22:33:44:66'
const withMac = (shell, options) => uninstall({host: 'box', mac: OTHER_MAC, ui: quietUi(), options,
  connect: async () => shell, loadState: async () => null, saveState: async () => {},
  dropCopies: async () => assert.fail('it deleted a copy'),
  readPayload: async () => ({copy: {}, home: {}, data: {freetvboxd: PROGRAM}})})

test('another box at the address gets no request and no finish', async () => {
  const changes = (shell) => shell.log.filter((line) => /^upload| request | run --finish/.test(line))
  const running = fakeShell()
  await assert.rejects(withMac(running, {deleteRecordings: true}), /Another box has this address now/)
  assert.deepEqual(changes(running), [])
  const stopped = fakeShell({status: 'requested b 1765000000\ndone check\nstarted yes\n'})
  await assert.rejects(withMac(stopped, {finish: true}), /Another box has this address now/)
  assert.deepEqual(changes(stopped), [])
})

test('a finish tells when the box had given up on some files', async () => {
  const finish = (output) => run(fakeShell({status: 'requested b 1765000000\ndone check\nstarted yes\n',
    finishAnswer: () => ({code: 0, output})}), {finish: true})
  assert.equal((await finish('handed over\nok')).filesStay, true)
  assert.equal((await finish('ok')).filesStay, false)
})
