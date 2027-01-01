import {test} from 'node:test'
import assert from 'node:assert/strict'
import {BACK_TO_FETCH_CLOSE_WORDS, closeWords, isBoxAway, sshCloseWords, stoppedNote} from '../src/renderer/stopped-words.js'
import {BRING_IN_PHASES, CLEAR_FETCH_PHASES, DRIVE_PHASES, ERASE_PHASES, FINISH_PHASES, INSTALL_PHASES, UNINSTALL_PHASES}
  from '../../installer/src/phases.js'

const note = (title, action = 'install', more = {}) => {
  const phases = {uninstall: UNINSTALL_PHASES, finish: FINISH_PHASES, 'bring-in': BRING_IN_PHASES,
    drive: DRIVE_PHASES, 'erase-drive': ERASE_PHASES, 'clear-fetch': CLEAR_FETCH_PHASES}[action] ?? INSTALL_PHASES
  return stoppedNote({action, title, index: phases.indexOf(title), ...more})
}
const NOTHING_LOST = /^Nothing was changed on the box, and your recordings are safe\./
const RESTART_WORDS = 'Your recordings are safe. After you switch the box off and on, the TV can ' +
  'show the Service Mode screen with a new IP address. If it does, click Find the box again. '
const LATER = 'To stop for now, click Quit. Open the installer later to carry on.'

test('the words for a stopped install fit the step', () => {
  assert.match(note('Copy Freetvbox to the box'), /Don’t press the number keys/)
  assert.equal(note('Restart the box'), RESTART_WORDS + LATER)
  assert.match(note('Set up the recorder'), /new IP address/)
  assert.match(note('Find TV channels'), /can’t record until the install is done/)
  assert.match(note('Bring in your recordings and settings'), /still on the hard drive/)
  assert.match(note('Restart and check'), /Freetvbox is on the box/)
})

test('at the first step of any run nothing was changed', () => {
  for (const action of ['install', 'update', 'repair', 'uninstall', 'bring-in', 'clear-fetch']) {
    assert.match(note('Check the box', action), NOTHING_LOST)
  }
  assert.match(note('Check again that the hard drive is empty', 'drive'), NOTHING_LOST)
  const nothingThisTime = `Nothing on the drive was changed this time. ${LATER}`
  assert.equal(note('Check the hard drive again', 'erase-drive'), nothingThisTime)
  assert.equal(note('Check again that the hard drive is empty', 'drive', {isUnfinished: true}), nothingThisTime)
})

test('a stopped finish never calls deleted recordings safe', () => {
  assert.equal(note('Check the box', 'finish', {level: 'b'}), `Your Fetch recordings are safe. ${LATER}`)
})

test('a stopped uninstall names the recordings that the choice keeps', () => {
  assert.equal(note('Restart the box', 'uninstall', {level: 'a'}),
    `Your Fetch and Freetvbox recordings are safe. ${LATER}`)
  assert.equal(note('Restart the box', 'uninstall', {level: 'b'}), `Your Fetch recordings are safe. ${LATER}`)
})

test('a stopped bring in and a stopped drive have their own line', () => {
  assert.equal(note('Finish', 'bring-in'), 'Your recordings are still on the hard drive. Some may ' +
    `not show on the TV yet. Click Try again to carry on with the rest. ${LATER}`)
  assert.equal(note('Set up the hard drive', 'drive'), `The drive was empty, so nothing is lost. ${LATER}`)
  for (const title of ERASE_PHASES.slice(1)) {
    assert.match(note(title, 'erase-drive'), /^Some or all of the old files on the drive may be gone\./)
  }
  assert.equal(note('Set up the hard drive', 'drive', {isUnfinished: true}), `You can start again. ${LATER}`)
})

test('a stopped trial says where the box is, only when it is back there', () => {
  const title = 'Record a 30-second test'
  assert.equal(note(title, 'install', {trial: 'reverted'}), 'Your recordings are safe. The box is ' +
    `back in Service Mode. Don’t press the number keys. ${LATER}`)
  assert.equal(note(title, 'install', {trial: 'failed'}), RESTART_WORDS + LATER)
})

test('a stopped repair says that the box may have only some of the new files', () => {
  INSTALL_PHASES.slice(1, -1).forEach((title) =>
    assert.match(note(title, 'repair'), /only some of the new files/))
})

test('an install kept after the SSH stop is not called lost or moved', () => {
  const title = 'Record a 30-second test'
  assert.equal(note(title, 'install', {trial: 'kept'}), `Your recordings are safe. ${LATER}`)
  assert.equal(isBoxAway({action: 'install', index: 5, trial: 'kept'}), false)
  assert.match(sshCloseWords({action: 'install'}).detail, /Leave the box on\./)
})

test('only the first restart and a trial can move the box to a new address', () => {
  assert.deepEqual(INSTALL_PHASES.map((_title, index) => isBoxAway({action: 'install', index})),
    INSTALL_PHASES.map((title) => title === 'Restart the box'))
  assert.equal(isBoxAway({action: 'install', index: 5, trial: 'reverted'}), true)
})

test('the question at the close of a way back gives both times and the way on', () => {
  assert.match(BACK_TO_FETCH_CLOSE_WORDS.detail, /less than a minute, or about 5 minutes if it removes files/)
  assert.match(BACK_TO_FETCH_CLOSE_WORDS.detail, /open the installer again and find the box\.$/)
})

test('the question at the close names the run, the same facts and the way to carry on', () => {
  const {message, detail} = closeWords({action: 'update', index: 1})
  assert.equal(message, 'The update is still running.')
  assert.match(detail, /^If you close now, it stops\. .*only some of the new files\. Open the installer again to carry on\.$/)
  assert.doesNotMatch(closeWords({action: 'install', index: 2}).detail, /click/)
})
