import {TRIAL_FAILED, TRIAL_REVERTED} from './install.js'
import {SSH_STOPPED} from './ssh-check.js'
import {BOX_RESTARTED, FREETVBOX_REMOVED, NOT_REMOVED} from './ssh-stop.js'

export const TRIAL_STOPS = {[TRIAL_REVERTED]: 'reverted', [TRIAL_FAILED]: 'failed', [SSH_STOPPED]: 'kept',
  [FREETVBOX_REMOVED]: 'removed', [BOX_RESTARTED]: 'failed', [NOT_REMOVED]: 'failed'}
