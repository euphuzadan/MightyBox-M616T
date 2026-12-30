import {CLEAR_STOPPED, DRIVE_WAS_EMPTY, ERASE_STOPPED, NOTHING_LOST, NOTHING_THIS_TIME, SET_UP_STOPPED, bringInStopped,
  uninstallStopped}
  from '../../../installer/src/stopped-lines.js'

export const stoppedNote = (run) => `${factsOf(run)} ${LATER}`

export const closeWords = ({action, index}) => ({
  message: `The ${action} is still running.`,
  detail: `If you close now, it stops. ${installFacts({action, index})} ${CARRY_ON}`
})

export const sshCloseWords = ({action}) => ({
  message: `The ${action} isn’t finished.`,
  detail: `${KEPT} ${CARRY_ON}`
})

export const signalCloseWords = ({action, page}) => ({
  message: `The ${action} isn’t finished.`,
  detail: `${page.isTrial ? KEPT_UNTIL_RESTART : 'Freetvbox stays on the box, and you can leave the box as it is.'} ${CARRY_ON}`
})

export const isBoxAway = ({action, index, trial = null}) => ['reverted', 'failed'].includes(trial) ||
  (action === 'install' && index === RESTART)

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
  if (trial === 'reverted') return TRIAL_REVERTED
  if (trial === 'kept') return RECORDINGS_SAFE
  return isBoxAway({action, index, trial}) ? NOT_BACK : installFacts({action, index})
}

const installFacts = ({action, index}) => {
  if (index < COPY) return NOTHING_LOST
  if (action !== 'install') return index < LAST_STEP ? HALF_UPDATED : INSTALLED
  if (index < RESTART) return NOT_STARTED
  if (index < SEARCH) return NOT_KEPT_YET
  if (index < IMPORT) return PART_INSTALLED
  return index === IMPORT ? IMPORTING : INSTALLED
}

const FIRST_STEPS = ['Check the box', 'Check again that the hard drive is empty',
  'Check the hard drive again']
const COPY = 1
const RESTART = 2
const SEARCH = 4
const IMPORT = 6
const LAST_STEP = 7

const LATER = 'To stop for now, click Quit. Open the installer later to carry on.'
const CARRY_ON = 'Open the installer again to carry on.'

const NOT_STARTED = 'Your recordings are safe, and you can leave the box as it is. Don’t press the ' +
  'number keys while the TV shows the Service Mode screen.'

const NOT_KEPT_YET = 'Your recordings are safe. If you switch the box off, it can go back to the ' +
  'Service Mode screen with a new IP address.'

const NOT_BACK = 'Your recordings are safe. After you switch the box off and on, the TV can show ' +
  'the Service Mode screen with a new IP address. If it does, click Find the box again.'

const TRIAL_REVERTED = 'Your recordings are safe. The box is back in Service Mode. Don’t press ' +
  'the number keys.'

const RECORDINGS_SAFE = 'Your recordings are safe.'

const KEPT = 'Freetvbox stays on the box for now. Leave the box on.'

const KEPT_UNTIL_RESTART = 'Freetvbox stays on the box until the box restarts. Then the TV shows the ' +
  'Service Mode screen.'

const PART_INSTALLED = 'Your recordings are safe, and you can leave the box as it is. It can’t ' +
  'record until the install is done.'

const IMPORTING = 'Your recordings are still on the hard drive, but some may not show on the TV ' +
  'yet. Leave the box on.'

const INSTALLED = 'Freetvbox is on the box and your recordings are safe. Only the last check is ' +
  'missing.'

const HALF_UPDATED = 'Your recordings are safe, but the box may have only some of the new files.'
