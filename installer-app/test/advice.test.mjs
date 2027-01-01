import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {guiAdvice, describeFailure, markExact, nameButton} from '../src/advice.js'
import {StepError, withAdvice} from '../../installer/src/ui.js'
import {backInServiceMode} from '../../installer/src/back-in-service-mode.js'
import {CLEAR_FETCH_ADVICE, fullDriveAdvice, notBackAdvice} from '../../installer/src/install.js'
import {bootstrapAlpine, requireInternet} from '../../installer/src/alpine.js'
import {PROBLEMS} from '../../installer/src/drive-words.js'
import {STOPPED_PART_WAY, driveNeeded, filesStay, unusualStart} from '../../installer/src/fetch-return.js'
import {coreSourcesInApp} from './core-sources.mjs'

const COMMAND = /freetvbox (install|find|doctor|fingerprint|uninstall|reset-pin|start-fetch)\b/
const CLI_WORDING = /run install|run the installer|run (the|this) command|run again|--[a-z]|terminal|press enter/i
const SHELL = /2>&1|&&|; /

const hasCliWording = (text) => COMMAND.test(text) || CLI_WORDING.test(text)

const adviceStrings = () => coreSourcesInApp()
  .flatMap((file) => adviceIn(fs.readFileSync(file, 'utf8')))

const adviceIn = (source) => {
  const starts = [...source.matchAll(/withAdvice\(|advice:|Advice = /g)].map(({index}) => index)
  return starts.flatMap((start) => {
    const window = source.slice(start, start + 700).split(/\n\s*\n|\n}\n/)[0]
    return [...window.matchAll(CHAIN)].filter((match) => !isErrorMessage(window, match.index))
      .map(([chain]) => joinChain(chain)).filter((text) => !SHELL.test(text))
  })
}

const LITERAL = String.raw`(?:'(?:[^'\\]|\\.)*'|\`(?:[^\`\\]|\\.)*\`)`
const CHAIN = new RegExp(`${LITERAL}(?:\\s*\\+\\s*${LITERAL})*`, 'g')

const isErrorMessage = (window, index) => /(new Error\(|ui\.\w+\(|ui\.step\()\s*$/
  .test(window.slice(0, index))

const joinChain = (chain) => [...chain.matchAll(new RegExp(LITERAL, 'g'))]
  .map(([literal]) => literal.slice(1, -1).replace(/\$\{[^}]*\}/g, 'x').replace(/\\'/g, '\''))
  .join('')

test('advice names a button that is on its page', () => {
  const lost = 'Check the address. Then click Search again.'
  assert.equal(nameButton({text: lost, buttons: ['Continue', 'Search again']}), lost)
  const onPage = ['Finish the install', 'Back']
  assert.equal(nameButton({text: lost, buttons: onPage}), 'Check the address. Then click Back and search again.')
  assert.equal(nameButton({text: 'Click Find the box again.', buttons: onPage}), 'Click Back and search again.')
  assert.equal(nameButton({text: 'Click Find the box again.', buttons: ['Continue', 'Search again']}), 'Click Search again.')
  assert.equal(nameButton({text: 'Click Try again.', buttons: onPage}), 'Click Finish the install.')
  assert.equal(nameButton({text: lost, buttons: ['Try again', 'Find the box again', 'Quit']}),
    'Check the address. Then click Find the box again.')
  assert.equal(nameButton({text: 'Click Try again for a new code.', buttons: ['Next']}),
    'Click Next for a new code.')
  assert.equal(nameButton({text: null, buttons: ['Next']}), '')
})

test('a way back that stopped part way leads to a new search, because the address changes', () => {
  assert.equal(guiAdvice(STOPPED_PART_WAY), 'Switch the box off and on at the wall. If the TV then ' +
    'shows the Service Mode screen, click Back and search again.')
})

test('unusual start-up settings lead to the wall switch, then to a bug report from the app', () => {
  assert.equal(guiAdvice(unusualStart().advice), 'Nothing was changed. Switch the box off and on at ' +
    'the wall, then try again. If you see this again, click “Copy the details for a bug report” and ' +
    'add them to a bug report.')
})

test('the installer files in the app leave out the terminal-only commands', () => {
  const names = coreSourcesInApp().map((file) => file.split(/[\\/]/).pop())
  for (const name of ['install.js', 'uninstall.js', 'manage.js', 'ssh.js', 'backup-file.js']) {
    assert.ok(names.includes(name), name)
  }
  assert.ok(!names.includes('failed-drive.js'))
})

test('finds the advice strings of the installer core', () => {
  assert.ok(adviceStrings().length >= 28, `found ${adviceStrings().length}`)
})

test('GUI advice never tells the user to run a command', () => {
  const leftovers = adviceStrings().map(guiAdvice).filter(hasCliWording)
  assert.deepEqual(leftovers, [])
})

test('the advice names the computer that installed Freetvbox', () => {
  assert.equal(guiAdvice('Run this command on Lounge-iMac, the computer that installed Freetvbox on the box.'),
    'Open this installer on Lounge-iMac, the computer that installed Freetvbox on the box.')
})

test('the aerial advice says to click Try again', () => {
  assert.equal(guiAdvice('Check the aerial cable is plugged into the box\'s RF IN socket, then ' +
    'run install again.'), 'Check that the aerial cable is in the RF IN socket on the back of the ' +
    'box. Then click Try again.')
})

test('the internet advice names the button that goes on without the check', async () => {
  const shell = {run: async () => ({code: 0, output: ''})}
  const payload = {data: {'bootstrap-alpine.sh': fs.readFileSync(
    new URL('../../alpine/bootstrap-alpine.sh', import.meta.url))}}
  const fetchImpl = async () => { throw new TypeError('fetch failed') }
  const {advice} = await requireInternet({shell, ui: {}, storage: {}, payload, fetchImpl})
    .catch((error) => error)
  assert.equal(guiAdvice(advice), 'Nothing was changed. Check that the internet works in your ' +
    'home. Then click Try again. If the internet works for the box and only this computer is ' +
    'blocked, try again and choose Install anyway.')
})

test('a box that reaches no download server gets advice for the app', async () => {
  const shell = {run: async () => ({code: 1, output: 'BOOTSTRAP STOP no Alpine mirror worked'})}
  const {advice} = await bootstrapAlpine({shell, isUnconfirmed: true}).catch((error) => error)
  assert.equal(guiAdvice(advice), 'The box needs internet access to download the recorder, and ' +
    'the clock of this computer must be right. Check both, then click Try again. To go back to ' +
    'Service Mode instead, switch the box off and on at the wall.')
})

test('the PhoenixDVR advice has its own words in the app', () => {
  const phoenix = {recordings: true}
  assert.equal(guiAdvice(fullDriveAdvice({phoenix})), 'Old Fetch recordings and PhoenixDVR ' +
    'recordings fill the hard drive. Copy off the ones you want, delete some in the Fetch ' +
    'software or in PhoenixDVR, then click Try again.')
  assert.match(guiAdvice(notBackAdvice({phoenix})),
    /^If PhoenixDVR starts, take its USB stick out of the box\. Switch the box off and on at the wall\./)
  for (const text of [fullDriveAdvice({phoenix}), fullDriveAdvice(), notBackAdvice({phoenix}),
    notBackAdvice()]) assert.equal(hasCliWording(guiAdvice(text)), false, text)
  assert.equal(guiAdvice(notBackAdvice({isKept: true})), 'Switch the box off and on at the wall. When the TV shows ' +
    'Freetvbox, click Try again.')
})

test('the stops of a box that skips its memory setting have no command line words in the app', async () => {
  const back = guiAdvice(backInServiceMode().advice)
  assert.match(back, /^Click Find the box again\. If it stops here again, click “Copy the details for a bug report”/)
  for (const text of [back, guiAdvice(filesStay().advice)]) assert.equal(hasCliWording(text), false, text)
})

test('a drive that is needed for the way back leads to a restart, a new search, then help', () => {
  const fromCheck = driveNeeded({tryAgain: 'Wait until the TV shows Service Mode, then run install again.'})
  for (const [error, search] of [[driveNeeded(), 'click Back and search again.'], [fromCheck, 'then click Search again.']]) {
    const text = guiAdvice(error.advice)
    assert.ok(text.includes(search), text)
    assert.match(text, /If you see this again, the hard drive may be failing\. To get help, click “Copy the details/)
    assert.equal(hasCliWording(text), false, text)
  }
})

test('the PhoenixDVR stop leads in the app to the page with the way to Fetch', () => {
  assert.equal(guiAdvice('To go back to the Fetch software, leave the stick out and run "freetvbox start-fetch 192.0.2.40".'),
    'To go back to the Fetch software, leave the stick out, then search for the box again and choose it.')
})

test('bug report advice points at the copy button', () => {
  const text = guiAdvice('Nothing was changed. Run "freetvbox fingerprint <address>" and add its ' +
    'output to a bug report.')
  assert.match(text, /^Nothing was changed\. To help Freetvbox support this box, click “Copy the details for a bug report”/)
})

test('advice with nothing to translate stays the same', () => {
  assert.equal(guiAdvice('Nothing was changed.'), 'Nothing was changed.')
  assert.equal(guiAdvice(undefined), '')
})

test('a failure shows the cause message and the GUI advice', () => {
  const cause = withAdvice(new Error('No TV signal on any frequency.'), 'Run install again.')
  const failure = describeFailure(new StepError({label: 'Find TV channels', cause}))
  assert.deepEqual(failure, {message: 'No TV signal on any frequency.', advice: 'Click Try again.'})
})

test('folders, files and addresses in a sentence are marked as exact words', () => {
  const cases = [
    ['Look in /Users/jane/.config/freetvbox/boxes/0c-56/known_hosts, then go on.',
      'Look in `/Users/jane/.config/freetvbox/boxes/0c-56/known_hosts`, then go on.'],
    ['Look in C:\\Users\\Jane Citizen\\.config\\freetvbox\\boxes.',
      'Look in `C:\\Users\\Jane Citizen\\.config\\freetvbox\\boxes`.'],
    ['No box answered at 192.168.1.52.', 'No box answered at `192.168.1.52`.'],
    ['Files stay in /tmp/sda1/PVR.', 'Files stay in `/tmp/sda1/PVR`.'],
    ['Version 0.133.0 is on the box.', 'Version 0.133.0 is on the box.'],
    ['Already `marked` at 192.168.1.52.', 'Already `marked` at 192.168.1.52.'],
  ]
  for (const [text, marked] of cases) assert.equal(markExact(text), marked)
})

test('no message about a hard drive names a command or a web address', () => {
  const advice = Object.values(PROBLEMS).map(([, text]) => guiAdvice(text))
  assert.ok(advice.length > 20)
  assert.deepEqual(advice.filter((text) => hasCliWording(text) || /https:/.test(text)), [])
})

test('the way to delete old Fetch recordings names the choice in the app', () => {
  assert.equal(guiAdvice(CLEAR_FETCH_ADVICE),
    'Click Find the box again and choose Delete old Fetch recordings.')
})
