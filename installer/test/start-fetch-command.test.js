import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {listeningUi, pretendProcess} from './stop-ui.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'start-fetch-command-'))
after(() => fs.rmSync(process.env.FREETVBOX_HOME, {recursive: true, force: true}))
const {runStartFetch} = await import('../src/start-fetch-command.js')
const {noteUnfinishedInstall, unfinishedInstall} = await import('../src/unfinished-install.js')

const MAC = '0c:56:5c:00:00:01'

const NOTHING = 'Nothing was changed on the box.'

const stoppedWith = async (started) => {
  const ui = listeningUi()
  const processEvents = pretendProcess()
  runStartFetch({ui, host: 'h', processEvents, start: async ({onStart}) => {
    if (started) onStart(started)
    await new Promise(() => {})
  }})
  return {code: await processEvents.stop(), lines: ui.lines}
}

test('Ctrl+C says what to do at each point of the way back', async () => {
  assert.deepEqual(await stoppedWith(null), {code: 130, lines: [NOTHING]})
  assert.deepEqual((await stoppedWith({isOlderBox: true})).lines, ['Leave the box on for 5 minutes. If the TV ' +
    'then still shows the Service Mode screen, run this command again.'])
  assert.match((await stoppedWith({isOlderBox: false})).lines[0], /^Leave the box on and run the command again\./)
})

test('a question without an answer says that nothing was changed', async () => {
  const stop = (isStarted) => runStartFetch({ui: listeningUi(), host: 'h', processEvents: pretendProcess(),
    start: async ({onStart}) => {
      if (isStarted) onStart({isOlderBox: true})
      throw Object.assign(new Error('No answer was typed.'), {code: 'no-answer'})
    }}).then(assert.fail, (error) => error)
  assert.equal((await stop(false)).stoppedLine, NOTHING)
  assert.equal((await stop(true)).stoppedLine, undefined)
})

test('the choices of an install that stopped go only when the box starts Fetch', async () => {
  const isKept = async (result) => {
    await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {source: 'fresh'}})
    await runStartFetch({ui: listeningUi(), host: 'h', processEvents: pretendProcess(), start: async () => result})
    return Boolean(await unfinishedInstall(MAC))
  }
  for (const result of [{dryRun: true}, {cancelled: true}, {mac: MAC, serviceMode: true}]) {
    assert.equal(await isKept(result), true, JSON.stringify(result))
  }
  assert.equal(await isKept({mac: MAC, serviceMode: false, isOlderBox: true}), false)
  assert.equal(await isKept({mac: MAC, serviceMode: false}), false)
})

test('each stage shows once, and the end says what the TV shows', async () => {
  const ui = listeningUi()
  await runStartFetch({ui, host: 'h', processEvents: pretendProcess(), start: async ({onStage}) => {
    for (const stage of ['One', 'One', 'Two']) onStage(stage)
    return {isOlderBox: true}
  }})
  assert.deepEqual(ui.lines.slice(0, 2), ['One', 'Two'])
  assert.match(ui.lines.at(-1), /still shows the Service Mode screen/)
})
