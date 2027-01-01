import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {listeningUi, pretendProcess} from './stop-ui.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'install-command-'))
after(() => fs.rmSync(process.env.FREETVBOX_HOME, {recursive: true, force: true}))
const {runInstallSteps} = await import('../src/install-command.js')
const {noteUnfinishedInstall, unfinishedInstall, forgetUnfinishedInstall} =
  await import('../src/unfinished-install.js')
const {TRIAL_REVERTED} = await import('../src/install.js')
const {FREETVBOX_REMOVED} = await import('../src/ssh-stop.js')
const {withStepNames} = await import('../src/step-names.js')
const {StepError, withAdvice} = await import('../src/ui.js')

const MAC = '0c:56:5c:00:00:01'
const CHOSEN = {answers: {source: 'file', 'restore-recordings': false}, withoutTv: true,
  backup: {name: 'a.json', file: '/saved/a.json'}}
const CARRY_ON = 'To carry on, run the same command again.'
const SAVED = 'The installer saved your choices and offers them again.'

const installThatStops = ({agreed = true, isUpdate = false, steps = [], error = new Error('it broke')}) =>
  async ({ui, options}) => {
    if (agreed) await options.onAgreed({mac: MAC, chosen: CHOSEN, isUpdate})
    for (const label of steps) await ui.step(label, async () => {})
    throw error
  }

const stopOf = async ({ui = listeningUi(), steps, ...how} = {}) => {
  await forgetUnfinishedInstall(MAC)
  return runInstallSteps({ui, host: 'h', processEvents: pretendProcess(), options: {},
    work: installThatStops({steps, ...how})}).then(assert.fail, (error) => error)
}

test('a stop says what is safe at that step and how to go on', async () => {
  const at = async (label, how) => (await stopOf({steps: ['Check the box', label], ...how})).stoppedLine
  assert.equal(await at('Copy Freetvbox to the box'), 'Your recordings are safe, and you can leave the box as ' +
    `it is. Don’t press the number keys while the TV shows the Service Mode screen. ${CARRY_ON} ${SAVED}`)
  assert.match(await at('Restart the box'), /^Your recordings are safe\. .*use that one\./)
  assert.match(await at('Start TVHeadend'), /new IP address\. To carry on, .*use that one\./)
  assert.match(await at('Set up TVHeadend and scan channels'), /can’t record until the install is done\. To carry on/)
  assert.match(await at('Import old Fetch recordings'), /^Your recordings are still on the hard drive/)
  assert.match(await at('Restart once more to prove everything starts by itself'), /^Freetvbox is on the box/)
  assert.ok((await at('Restart once more to prove everything starts by itself')).endsWith(CARRY_ON))
  assert.match(await at('Restart the box', {isUpdate: true}), /only some of the new files\. To carry on, run the same command again\. The/)
})

test('a stop before the box changes says so once, and only a new note goes away', async () => {
  const early = await stopOf({agreed: false, steps: ['Check the box']})
  assert.equal(early.stoppedLine, 'Nothing was changed on the box, and your recordings are safe.')
  const said = await stopOf({agreed: false, error: withAdvice(new Error('No.'), 'Nothing was changed. Wait.')})
  assert.equal(said.stoppedLine, undefined)
  const untouched = await stopOf({steps: ['Back up the boot settings on the box']})
  assert.equal(untouched.stoppedLine, `Nothing was changed on the box, and your recordings are safe. ${CARRY_ON}`)
  assert.equal(await unfinishedInstall(MAC), null)
  await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {source: 'fresh'}})
  const again = await runInstallSteps({ui: listeningUi(), host: 'h', processEvents: pretendProcess(), options: {},
    work: installThatStops({})}).catch((error) => error)
  assert.ok(again.stoppedLine.endsWith(SAVED))
  assert.equal((await unfinishedInstall(MAC)).answers.source, 'file')
})

test('a second stop of an update keeps the words of an update, and of a first install its own', async () => {
  const twice = async (first, second) => {
    await stopOf({steps: ['Copy Freetvbox to the box'], isUpdate: first})
    const {stoppedLine} = await runInstallSteps({ui: listeningUi(), host: 'h', processEvents: pretendProcess(), options: {},
      work: installThatStops({isUpdate: second, steps: ['Copy Freetvbox to the box']})}).catch((error) => error)
    return stoppedLine
  }
  assert.match(await twice(true, true), /^Your recordings are safe, but the box may have only some of the new files\./)
  assert.match(await twice(false, true), /Don’t press the number keys/)
})

test('the choices stay for the next run and for the app', async () => {
  await stopOf({steps: ['Copy Freetvbox to the box']})
  assert.deepEqual(await unfinishedInstall(MAC), {action: 'install', answers: CHOSEN.answers,
    backupFile: '/saved/a.json', withoutTv: true, settingsCame: false})
})

test('with --yes nothing is said about questions', async () => {
  const error = await stopOf({ui: listeningUi({interactive: false}), steps: ['Copy Freetvbox to the box']})
  assert.ok(error.stoppedLine.endsWith(CARRY_ON))
})

test('a stop in the drive set-up never says that nothing was changed', async () => {
  const label = 'Set up the hard drive'
  const error = await stopOf({agreed: false, steps: [label], error: new StepError({label, cause: new Error('x')})})
  assert.equal(error.stoppedLine, 'The drive was empty, so nothing is lost.')
  const erased = Object.assign(new Error('x'), {stoppedLine: 'gone'})
  assert.equal((await stopOf({agreed: false, steps: ['Erase the hard drive'], error: erased})).stoppedLine, 'gone')
  const ready = await stopOf({agreed: false, steps: ['Write and read a test file on the hard drive']})
  assert.equal(ready.stoppedLine, 'The hard drive is ready, but Freetvbox isn’t installed.')
})

test('a stopped trial names where the box is, and a removed Freetvbox leaves no note', async () => {
  const stopped = (code) => stopOf({steps: ['Start TVHeadend'], error: Object.assign(new Error('x'), {code})})
  assert.equal((await stopped(TRIAL_REVERTED)).stoppedLine,
    'Your recordings are safe. The box is back in Service Mode. Don’t press the number keys.')
  assert.equal((await stopped(FREETVBOX_REMOVED)).stoppedLine, undefined)
  assert.equal(await unfinishedInstall(MAC), null)
})

test('Ctrl+C says the same as a stop, with short step names too, and ends the program', async () => {
  const stoppedAt = async (label) => {
    await forgetUnfinishedInstall(MAC)
    const ui = listeningUi()
    const processEvents = pretendProcess()
    runInstallSteps({ui, steps: withStepNames({ui}), host: 'h', processEvents, options: {},
      work: async ({ui: given, options}) => {
        await options.onAgreed({mac: MAC, chosen: CHOSEN, isUpdate: false})
        await given.step(label, () => new Promise(() => {}))
      }})
    await new Promise((resolve) => setTimeout(resolve, 20))
    ui.lines.length = 0
    return {code: await processEvents.stop(), lines: ui.lines}
  }
  const {code, lines} = await stoppedAt('Copy Freetvbox to the box')
  assert.equal(code, 130)
  assert.equal(lines[0], 'You stopped the install.')
  assert.match(lines[1], /^Your recordings are safe/)
  assert.equal(lines[2], `${CARRY_ON} ${SAVED}`)
  assert.equal((await stoppedAt('Erase the hard drive')).lines[1],
    'Some or all of the old files on the drive may be gone.')
})
