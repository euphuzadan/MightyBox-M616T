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

const installWith = async (answers) => {
  const events = []
  const pages = []
  const controller = createController({appVersion: '1.0.15', platform: 'test',
    core: createFakeCore({env: {FREETVBOX_FAKE_STEP_MS: '0', FREETVBOX_FAKE_NO_SIGNAL: '1'}}),
    emit: (event) => {
      events.push(event)
      if (event.kind !== 'no-signal') return
      pages.push(controller.signalPage())
      setImmediate(() => controller.answerPrompt({id: event.id, answer: answers.shift()}))
    }})
  await controller.checkBox({host: '192.0.2.40'})
  const reply = await controller.run({host: '192.0.2.40', mac: '02:00:00:00:00:40', action: 'install',
    answers: {source: 'fetch', 'import-recordings': true}})
  return {reply, events, pages, controller}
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
  const last = new Map(events.filter(({type}) => type === 'phase').map(({index, status}) => [index, status]))
  assert.deepEqual([4, 5, 6, 7].map((index) => last.get(index)), ['done', 'skipped', 'skipped', 'done'])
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
