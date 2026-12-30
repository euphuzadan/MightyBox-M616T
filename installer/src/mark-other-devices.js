import {isFreetvboxPrompt} from './box-login.js'
import {arpTable} from './discover.js'
import {othersLast} from './other-device.js'
import {isBoxMac, neighboursIn} from './reach-network.js'
import {openShell} from './telnet.js'

export const markOtherDevices = async ({boxes, readArp = arpTable, isFetch = hasFetchFiles}) => {
  if (!boxes.some(isDoubtful)) return boxes
  const listed = neighboursIn(await readArp().catch(() => ''))
  const hasBoxMac = ({host}) => listed.some((entry) => entry.host === host && isBoxMac(entry.mac))
  return othersLast(await Promise.all(boxes.map(async (found) => {
    if (!isDoubtful(found) || hasBoxMac(found) || await isFetch(found)) return found
    return {...found, isOther: true}
  })))
}

export const hasFetchFiles = async ({host, open = openShell}) => {
  const shell = await open({host, timeoutMs: SIGN_IN_MS}).catch(() => null)
  if (!shell) return false
  try {
    return await isFetchShell(shell)
  } catch {
    return false
  } finally {
    shell.close?.()
  }
}

export const isFetchShell = async (shell) =>
  (await shell.run(FETCH_CHECK, {timeoutMs: SIGN_IN_MS})).output.includes(FETCH_WORD)

const SIGN_IN_MS = 4000
const FETCH_WORD = 'FETCH_FILES'
const FETCH_CHECK = `[ -d /home/hybroad/lib ] && echo ${FETCH_WORD}; true`

const isDoubtful = ({kind, banner}) => kind === 'service-mode' && !isFreetvboxPrompt(banner)
