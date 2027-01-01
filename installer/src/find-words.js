import {isFreetvboxPrompt} from './box-login.js'
import {macEnd} from './reach-words.js'
import {noReplyLine} from './no-reply-words.js'
import {SILENT_WORDS} from './silent-box.js'
import {UNFINISHED} from './uninstall-target.js'

export const boxRow = (found) => [addressList(found), stateOf(found)]

export const boxLine = (found) => {
  if (found.isSilent) return repairLine(found.host)
  if (found.isHung) return noReplyLine(found.host)
  return found.kind === UNFINISHED ? UNINSTALL_LINES[found.uninstall](found.host) : null
}

export const repairLine = (host) => `${SILENT_WORDS} To fix it, run "freetvbox install ${host}".`

const stateOf = (found) => {
  if (found.kind === 'installed') {
    return `Freetvbox ${found.version || '(old version)'} installed, ${found.isSilent
      ? 'nothing shows on the TV' : `${found.tuners} tuners`}, MAC ${found.mac || 'unknown'}`
  }
  const end = found.mac ? `, MAC ends in ${macEnd(found.mac)}` : ''
  if (found.kind === UNFINISHED) return `${UNINSTALL_STATES[found.uninstall]}${end}`
  if (found.locked && isFreetvboxPrompt(found.banner)) {
    return 'Fetch Mighty with Freetvbox, saved password not on this computer'
  }
  return `Service Mode (${found.isHung ? 'no reply from the box' : 'ready to install'})${end}`
}

const UNINSTALL_STATES = {stopped: 'Fetch Mighty with an unfinished uninstall',
  running: 'Fetch Mighty, uninstalling', waiting: 'Fetch Mighty, about to uninstall'}

const UNINSTALL_LINES = {
  stopped: (host) => `The last uninstall didn’t finish. To finish it, run "freetvbox uninstall ${host}".`,
  running: (host) => `The box at ${host} is uninstalling Freetvbox. Leave it on.`,
  waiting: (host) => `To start the uninstall, switch the box at ${host} off and on at the wall.`,
}

const addressList = (found) => found.addresses?.length > 1
  ? found.addresses.map(({host, network}) => `${host} (${network})`).join(', ')
  : found.host
