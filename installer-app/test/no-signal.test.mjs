import {test} from 'node:test'
import assert from 'node:assert/strict'
import {createController} from '../src/controller.js'
import {createFakeCore} from '../src/fake-core.js'
import {createGuiUi} from '../src/gui-ui.js'
import {guiAdvice} from '../src/advice.js'
import {stopNotice} from '../src/finish-notice.js'
import {fixtures} from '../src/renderer/fixtures.js'
import {signalCloseWords} from '../src/renderer/stopped-words.js'
import {renderParts} from '../src/renderer/views.js'
import {noSignal} from '../../installer/src/no-signal.js'
import {noSignalPage} from '../../installer/src/no-signal-words.js'
import {installPlan} from '../../installer/src/phases.js'

const buttonsOf = (name) => [...renderParts(fixtures[name]).actions
  .matchAll(/class="btn (quiet|primary)[^"]*"[^>]*data-action="([^"]+)"/g)].map(([, kind, action]) => `${kind} ${action}`)

const installWith = async (answers, {withoutTv, env, action = 'install', chosen = {source: 'fetch', 'import-recordings': true}} = {}) => {
  const events = []
  const pages = []
  const controller = createController({appVersion: '1.0.15', platform: 'test',
    core: createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_NO_SIGNAL: '1', ...env}}),
    emit: (event) => {
      events.push(event)
      if (event.kind !== 'no-signal') return
      pages.push(controller.signalPage())
      setImmediate(() => controller.answerPrompt({id: event.id, answer: answers.shift()}))
    }})
  await controller.checkBox({host: '192.0.2.40'})
  const reply = await controller.run({host: '192.0.2.40', mac: '02:00:00:00:00:40', action,
    answers: chosen, ...(withoutTv !== undefined && {withoutTv})})
  return {reply, events, pages, controller}
}

const statusesOf = (events) => {
  const last = new Map(events.filter(({type}) => type === 'phase').map(({index, status}) => [index, status]))
  return installPlan.phases.map((_, index) => last.get(index))
}

test('Try again is the main button, and only an untested version can go back to Fetch', () => {
  const others = ['quiet signal-continue', 'primary signal-again']
  for (const name of ['no-signal', 'no-signal-trial', 'no-signal-repair']) {
    assert.deepEqual(buttonsOf(name), name === 'no-signal-trial' ? ['quiet signal-stop', ...others] : others)
    assert.equal(renderParts(fixtures[name]).overlay, '')
  }
})

test('try again asks once more, and continue ends without TV channels', async () => {
  const {reply, events, pages, controller} = await installWith(['again', 'continue'])
  assert.equal(pages.length, 2)
  assert.equal(pages[0].title, 'No TV signal')
  assert.equal(controller.signalPage(), null)
  assert.equal(reply.result.isWithoutTv, true)
  assert.deepEqual(reply.result.withoutTv.map(({title}) => title), ['TV channels', 'Recordings and settings'])
  assert.deepEqual(statusesOf(events).slice(4), ['done', 'skipped', 'skipped', 'done'])
})

test('Going back and an answer that never came end in the page that stopped', async () => {
  for (const answer of ['stop', null]) {
    const {reply} = await installWith([answer])
    assert.equal(reply.error.message, 'No TV signal on any frequency.')
    assert.doesNotMatch(reply.error.advice, /--|run install/)
  }
})

test('the question never counts as answered by the choices made before the install', async () => {
  const asked = []
  const ui = createGuiUi({plan: installPlan, emit: () => {}, answers: {},
    prompt: async (question) => { asked.push(question); return null }})
  assert.equal(await ui.chooseWithoutSignal(noSignalPage({channels: 0})), null)
  assert.equal(asked[0].kind, 'no-signal')
})

test('the advice names no command-line option', () => {
  assert.equal(guiAdvice(noSignal().advice), 'Check that the aerial cable is in the RF IN socket on the back ' +
    'of the box. Then click Try again.')
})

test('a message on the computer says that the install waits', () => {
  assert.equal(stopNotice({type: 'prompt', kind: 'no-signal', page: noSignalPage({channels: 0})}).title, 'No TV signal')
})

test('the words before the window closes differ for an untested version', () => {
  const words = (page) => signalCloseWords({action: 'install', page: noSignalPage({channels: 0, ...page})}).detail
  assert.match(words({}), /you can leave the box as it is/)
  assert.match(words({isTrial: true}), /until the box restarts/)
})

test('the last page has the scan first and no channel count', () => {
  const {view} = renderParts(fixtures['done-without-tv'])
  assert.match(view, /Freetvbox is ready, without TV channels/)
  assert.match(view, /Scan for channels/)
  assert.doesNotMatch(view, /0 TV channels/)
  assert.match(view, /to add radio and TV streams or use your phone as a remote\./)
  assert.match(renderParts(fixtures['done-without-tv-trial']).view, /TV isn’t tested/)
  assert.match(renderParts(fixtures['no-signal-steps']).view, /Skipped/)
  assert.match(renderParts(fixtures['installed-needs-scan']).view, /Needs TV channels first/)
})

test('an install without TV channels never looks for a signal, and ends on the page for it', async () => {
  const {reply, events, pages} = await installWith([], {withoutTv: true, env: {FREETVBOX_FAKE_NO_SIGNAL: '0'}})
  assert.deepEqual([pages, reply.result.isWithoutTv, reply.result.channels], [[], true, 0])
  assert.deepEqual(reply.result.withoutTv.map(({title}) => title), ['TV channels', 'Recordings and settings'])
  assert.deepEqual(statusesOf(events), ['done', 'done', 'done', 'done', 'skipped', 'skipped', 'skipped', 'done'])
  assert.equal(events.some(({kind}) => kind === 'signal-search'), false)
})

test('a trial without TV channels says at the end that TV is not tested', async () => {
  const {reply} = await installWith([], {withoutTv: true, env: {FREETVBOX_FAKE_TRIAL: '1'}, chosen: {source: 'fresh'}})
  assert.deepEqual(reply.result.withoutTv.map(({title}) => title), ['TV channels', 'TV isn’t tested'])
})

const coreWith = (seen, env = {}) => {
  const fake = createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', ...env}})
  return {...fake, install: async (args) => {
    seen.push(args.options.chosen?.withoutTv)
    return fake.install(args)
  }}
}

test('the choice is kept when the install stops, and an update never has it', async () => {
  const seen = []
  const controller = createController({appVersion: '1.0.15', platform: 'test', emit: () => {},
    core: coreWith(seen, {FREETVBOX_FAKE_FAIL: 'Start TVHeadend'})})
  const box = {host: '192.0.2.40', mac: '02:00:00:00:00:40'}
  const answers = {source: 'fresh', 'import-recordings': false}
  await controller.checkBox(box)
  assert.ok((await controller.run({...box, action: 'install', answers, withoutTv: true})).error)
  const {unfinished} = await controller.checkBox(box)
  assert.deepEqual([unfinished.withoutTv, unfinished.answers], [true, answers])
  assert.equal((await controller.run({...box, ...unfinished, isCarryingOn: true})).result.isWithoutTv, true)
  assert.equal((await controller.checkBox(box)).unfinished, null)
  await controller.run({host: '192.0.2.52', mac: '02:00:00:00:00:52', action: 'update', withoutTv: true})
  assert.deepEqual(seen, [true, true, undefined])
})

test('a change of mind after a stop looks for channels again', async () => {
  const seen = []
  const controller = createController({appVersion: '1.0.15', platform: 'test', emit: () => {},
    core: coreWith(seen, {FREETVBOX_FAKE_STOPPED_SERVICE: '1', FREETVBOX_FAKE_CHOSE_WITHOUT_TV: '1'})})
  const box = {host: '192.0.2.40', mac: '02:00:00:00:00:40'}
  assert.equal((await controller.checkBox(box)).unfinished.withoutTv, true)
  const {result} = await controller.run({...box, action: 'install', answers: {source: 'fresh'}, withoutTv: false})
  assert.deepEqual([seen, result.isWithoutTv, result.channels], [[false], false, 34])
})

const viewOf = (name) => renderParts(fixtures[name]).view

test('the choice is on Confirm of a first install only, with Find my TV channels chosen', () => {
  assert.match(viewOf('confirm-first'), /aria-checked="true"[^>]*data-choice="find-tv"/)
  assert.match(viewOf('confirm-without-tv'), /aria-checked="true"[^>]*data-choice="without-tv"/)
  for (const name of ['confirm-has-channels', 'installed-same', 'bring-in']) {
    assert.doesNotMatch(viewOf(name), /choose-tv/)
  }
})

test('without TV channels, every row to bring in is off with its reason, and Install still works', () => {
  for (const name of ['confirm-without-tv', 'confirm-without-tv-file', 'confirm-without-tv-installs']) {
    const view = viewOf(name)
    const rows = [...view.matchAll(/<button[^>]*data-action="(?:toggle-choice|choose-source|choose-file)"[^>]*>/g)]
    assert.ok(rows.length > 2, name)
    assert.deepEqual(rows.filter(([row]) => !row.includes('disabled')), [], name)
    assert.match(view, /Needs TV channels first\./)
    assert.doesNotMatch(view, /Untick it|Anything you untick/)
    assert.doesNotMatch(renderParts(fixtures[name]).actions, /data-action="install"[^>]*disabled/)
  }
  assert.doesNotMatch(viewOf('confirm-without-tv-nothing'), /Needs TV channels first|stay|starts with your TV/)
})

test('an untested version has one notice only, for the choice that is made', () => {
  const says = (name) => [/record and play TV/, /only that a video plays/].map((words) => words.test(viewOf(name)))
  assert.deepEqual([says('confirm-trial'), says('confirm-without-tv-trial')], [[true, false], [false, true]])
})

test('while the box goes back to Fetch, the choice is off', () => {
  const {view} = renderParts({...fixtures['confirm-first'], goingBack: true})
  assert.equal([...view.matchAll(/data-action="choose-tv"[^>]*disabled/g)].length, 2)
})

const nextOf = (view) => /Next: ([^<]+)</.exec(view)?.[1]

test('the next step is one that runs, also after a search that found no signal', () => {
  assert.equal(nextOf(viewOf('progress-without-tv')), 'Restart and check')
  assert.equal(nextOf(viewOf('progress-recorder')), 'Find TV channels')
  const {prompt, ...running} = fixtures['no-signal']
  assert.equal(nextOf(renderParts({...running, skipsTv: true}).view), 'Restart and check')
  assert.equal(nextOf(renderParts(running).view), 'Record a 30-second test')
})

test('every step that the choice leaves out says Skipped from the start', () => {
  const rows = renderParts({...fixtures['progress-without-tv'], showSteps: true}).view.split('<li ').slice(1)
  assert.deepEqual(rows.map((row) => row.includes('Skipped')),
    [false, false, false, false, true, true, true, false])
})

test('without TV channels the page never shows a step that is left out', async () => {
  const {events} = await installWith([], {withoutTv: true})
  const shown = events.filter(({type, status}) => type === 'phase' && status === 'running').map(({index}) => index)
  assert.deepEqual(shown, [0, 1, 2, 3, 7])
})

test('a message about the box stands above the choices, and one about the file under them', () => {
  const placeOf = (notice) => {
    const {view} = renderParts({...fixtures['confirm-first'], notice: {kind: 'error', title: 'Stopped here', ...notice}})
    return view.indexOf('Stopped here') < view.indexOf('choose-tv')
  }
  assert.deepEqual([placeOf({}), placeOf({mustStayOn: true}), placeOf({isAboutFile: true})], [true, true, false])
})

test('while the box goes back to Fetch, Confirm names the part that runs, as the older box page does', () => {
  const goingBack = 'Removing the files of the earlier install…'
  for (const name of ['confirm-first', 'older-box']) {
    assert.match(renderParts({...fixtures[name], goingBack}).view, /Removing the files of the earlier install…/, name)
    assert.match(renderParts({...fixtures[name], goingBack: true}).view, /Going back to Fetch…/, name)
  }
})
