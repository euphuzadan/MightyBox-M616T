import {NOTHING_LOST} from './stopped-lines.js'

export const installFacts = ({action, index}) => {
  if (index < COPY) return NOTHING_LOST
  if (action !== 'install') return index < LAST_STEP ? HALF_UPDATED : INSTALLED
  if (index < RESTART) return NOT_STARTED
  if (index < SEARCH) return NOT_KEPT_YET
  if (index < IMPORT) return PART_INSTALLED
  return index === IMPORT ? IMPORTING : INSTALLED
}

export const stoppedInstallFacts = ({action, index, trial = null}) => {
  if (trial === 'reverted') return TRIAL_REVERTED
  if (trial === 'kept') return RECORDINGS_SAFE
  return isBoxAway({action, index, trial}) ? NOT_BACK : installFacts({action, index})
}

export const isBoxAway = ({action, index, trial = null}) => ['reverted', 'failed'].includes(trial) ||
  (action === 'install' && index === RESTART)

export const COPY = 1
const RESTART = 2
const SEARCH = 4
const IMPORT = 6
const LAST_STEP = 7

const NOT_STARTED = 'Your recordings are safe, and you can leave the box as it is. Don’t press the ' +
  'number keys while the TV shows the Service Mode screen.'

const NOT_KEPT_YET = 'Your recordings are safe. If you switch the box off, it can go back to the ' +
  'Service Mode screen with a new IP address.'

const NOT_BACK = 'Your recordings are safe. After you switch the box off and on, the TV can show ' +
  'the Service Mode screen with a new IP address.'

const TRIAL_REVERTED = 'Your recordings are safe. The box is back in Service Mode. Don’t press ' +
  'the number keys.'

const RECORDINGS_SAFE = 'Your recordings are safe.'

const PART_INSTALLED = 'Your recordings are safe, and you can leave the box as it is. It can’t ' +
  'record until the install is done.'

const IMPORTING = 'Your recordings are still on the hard drive, but some may not show on the TV ' +
  'yet. Leave the box on.'

const INSTALLED = 'Freetvbox is on the box and your recordings are safe. Only the last check is ' +
  'missing.'

const HALF_UPDATED = 'Your recordings are safe, but the box may have only some of the new files.'
