import {CLEAR_STOPPED, DRIVE_WAS_EMPTY, ERASE_STOPPED, NOTHING_LOST, NOTHING_THIS_TIME, SET_UP_STOPPED, bringInStopped,
  uninstallStopped}
  from '../../../installer/src/stopped-lines.js'
import {installFacts, isBoxAway, stoppedInstallFacts} from '../../../installer/src/install-stopped.js'

export {isBoxAway}

export const stoppedNote = (run) => `${factsOf(run)} ${LATER}`

export const closeWords = ({action, index}) => ({
  message: `The ${action} is still running.`,
  detail: `If you close now, it stops. ${installFacts({action, index})} ${CARRY_ON}`
})

export const BACK_TO_FETCH_CLOSE_WORDS = {
  message: 'The installer is still working on the box.',
  detail: 'It sets the box to start the Fetch software. That takes less than a minute, or about 5 minutes ' +
    'if it removes files of an earlier install first. If you close now, leave the box on for 5 minutes. If the ' +
    'TV then still shows the Service Mode screen, open the installer again and find the box.'
}

export const sshCloseWords = ({action}) => ({
  message: `The ${action} isn’t finished.`,
  detail: `${KEPT} ${CARRY_ON}`
})

export const signalCloseWords = ({action, page}) => ({
  message: `The ${action} isn’t finished.`,
  detail: `${page.isTrial ? KEPT_UNTIL_RESTART : 'Freetvbox stays on the box, and you can leave the box as it is.'} ${CARRY_ON}`
})

const factsOf = ({action, index, title, level = null, trial = null, isUnfinished = false}) => {
  if (['finish', 'follow'].includes(action)) return uninstallStopped(level)
  if (FIRST_STEPS.includes(title)) {
    return action === 'erase-drive' || isUnfinished ? NOTHING_THIS_TIME : NOTHING_LOST
  }
  if (action === 'uninstall') return uninstallStopped(level)
  if (action === 'bring-in') return bringInStopped('Click Try again')
  if (action === 'clear-fetch') return CLEAR_STOPPED
  if (action === 'drive') return isUnfinished ? SET_UP_STOPPED : DRIVE_WAS_EMPTY
  if (action === 'erase-drive') return ERASE_STOPPED
  const facts = stoppedInstallFacts({action, index, trial})
  return isBoxAway({action, index, trial}) && trial !== 'reverted' ? `${facts} ${FIND_AGAIN}` : facts
}

const FIRST_STEPS = ['Check the box', 'Check again that the hard drive is empty',
  'Check the hard drive again']
const LATER = 'To stop for now, click Quit. Open the installer later to carry on.'
const CARRY_ON = 'Open the installer again to carry on.'

const FIND_AGAIN = 'If it does, click Find the box again.'

const KEPT = 'Freetvbox stays on the box for now. Leave the box on.'

const KEPT_UNTIL_RESTART = 'Freetvbox stays on the box until the box restarts. Then the TV shows the ' +
  'Service Mode screen.'
