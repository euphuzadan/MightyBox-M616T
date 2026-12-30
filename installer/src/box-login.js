import {execFile} from 'node:child_process'
import fs from 'node:fs/promises'
import {promisify} from 'node:util'
import {isMac, knownBoxes} from './state.js'

const LINUX_NEIGHBOURS = '/proc/net/arp'
const LOGIN_NAME = /(?:^|\s)freetvbox-([0-9a-f]{4}) login:\s*$/i
const FREETVBOX_LOGIN = /(?:^|\s)freetvbox(-[0-9a-f]{4})? login:/i
const MAC_IN_TEXT = /\b[0-9a-f]{1,2}(?:[:-][0-9a-f]{1,2}){5}\b/i

export const boxNameIn = (prompt) => LOGIN_NAME.exec(prompt || '')?.[1].toLowerCase() || null

export const isFreetvboxPrompt = (prompt) => FREETVBOX_LOGIN.test(prompt || '')

export const passwordForBox = ({host, mac = null, password = null, readBoxes = knownBoxes,
  readMac = neighbourMac}) => async (prompt) => {
  const named = boxNameIn(prompt)
  if (named && mac && named !== endOf(mac)) return null
  if (password) return password
  const boxes = (await readBoxes().catch(() => [])).filter((state) => state.rootPassword)
  if (named) {
    return onlyPassword(boxes.filter((state) => endOf(state.mac) === named &&
      (!mac || sameMac(state.mac, mac))))
  }
  const real = mac || await readMac({host}).catch(() => null)
  return onlyPassword(boxes.filter((state) => real && sameMac(state.mac, real)))
}

export const neighbourMac = async ({host, readTable = neighbourTable}) => {
  const line = String(await readTable({host})).split('\n')
    .find((text) => text.split(/[\s()]+/).includes(host))
  const found = MAC_IN_TEXT.exec(line || '')?.[0]
  const mac = found?.split(/[:-]/).map((part) => part.padStart(2, '0')).join(':').toLowerCase()
  return isMac(mac) ? mac : null
}

const neighbourTable = async ({host}) => {
  if (process.platform === 'linux') return fs.readFile(LINUX_NEIGHBOURS, 'utf8')
  const flag = process.platform === 'win32' ? '-a' : '-n'
  return (await promisify(execFile)('arp', [flag, host], {timeout: 3000})).stdout
}

const onlyPassword = (boxes) => boxes.length === 1 ? boxes[0].rootPassword : null

const endOf = (mac) => String(mac || '').replace(/:/g, '').slice(-4).toLowerCase()

const sameMac = (a, b) => String(a || '').toLowerCase() === String(b || '').toLowerCase()
