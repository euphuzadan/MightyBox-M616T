import {doctor, isShortReport} from '../../installer/src/manage.js'
import {loginSaved} from '../../installer/src/box-facts.js'
import {reportText} from '../../installer/src/report-text.js'
import {NO_REPLY, OTHER_COMPUTER} from './report-words.js'

export const readBoxReport = async ({host, mac, read = doctor, hasLogin = loginSaved}) => {
  try {
    const report = await read({host, mac})
    return {text: reportText({report}), isShort: isShortReport(report)}
  } catch (error) {
    throw Object.assign(error, {reportStop: await stopOf({error, mac, hasLogin})})
  }
}

const stopOf = async ({error, mac, hasLogin}) => {
  if (NO_REPLY_CODES.includes(error.code)) return NO_REPLY
  if (error.code !== 'auth' || error.isOther) return null
  return !error.keyRefused && await hasLogin(mac) ? NO_REPLY : OTHER_COMPUTER
}

const NO_REPLY_CODES = ['connect', 'closed', 'timeout', 'ssh']
