import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, apiText} from './dom.js'
import {countText, namesText, timeText} from './format.js'
import {parental, settingsPin} from './parental.js'
import {waitText} from './pin-ask.js'
import {setSettingsSummary} from './settings.js'

const LARGEST_FILE = 256 * 1024
const NOT_A_BACKUP = 'That file is not a compatible backup.'
const AFTER_DOWNLOAD_MS = 2000
const MINUTE = 60
const RESTORE_MS = 5 * MINUTE * 1000

export const backupStore = reactive({savedAt: null, chosen: null, restoring: false})

export const refreshLastBackup = async () => {
  try {
    backupStore.savedAt = (await api('GET', 'backup/last')).saved_at
    setSettingsSummary('backup', backupStore.savedAt ? dateText(backupStore.savedAt) : 'None yet')
  } catch (error) {
    if (error.status === 401) throw error
  }
}

export const refreshAfterDownload = () =>
  setTimeout(() => refreshLastBackup().catch(() => {}), AFTER_DOWNLOAD_MS)

export const readBackupFile = async (file) => {
  if (file.size > LARGEST_FILE) throw new Error(NOT_A_BACKUP)
  const text = await file.text()
  return {text, name: file.name, savedAt: savedAtOf(text)}
}

export const restoreBackup = async ({text}, ask = askForSettingsPin) => {
  const {on} = await api('GET', 'settings-lock')
  const pin = on ? await ask() : null
  if (on && !pin) return null
  try {
    return await sendRestore({text, pin})
  } catch (error) {
    if (error.status === 403) parental.pin = null
    const wait = error.data?.wait_seconds ?? 0
    if (error.status === 429 || (error.status === 403 && wait > 0)) {
      throw new Error(waitText(wait || MINUTE))
    }
    throw error
  }
}

const askForSettingsPin = () =>
  settingsPin('Restoring a backup replaces the settings on the box.')

const sendRestore = ({text, pin}) => apiText('POST', 'backup/restore',
  `{${pin ? `"pin":${JSON.stringify(pin)},` : ''}"backup":${text}}`, RESTORE_MS)

export const restoredText = ({restarting}) => `Backup restored. ${restartText(restarting)}`

export const restartText = (restarting) => restarting
  ? 'MightyBox is restarting.'
  : 'Restart MightyBox to use it.'

export const seriesChanges = ({series_left_out: leftOut = [],
  series_switched_off: switchedOff = [], series_kept: kept = []}) => [
  leftOut.length && `${countText(leftOut.length, 'series recording')} not restored: ${
    namesText(leftOut)}.`,
  switchedOff.length && `Paused: ${namesText(switchedOff)}.`,
  kept.length && `Kept from this box: ${namesText(kept)}.`,
].filter(Boolean)

export const savedText = (epochSeconds, clock) => epochSeconds
  ? `${dateText(epochSeconds)}, ${timeText(epochSeconds, clock)}`
  : 'None yet'

const savedAtOf = (text) => {
  const backup = parsed(text)
  const dated = Number.isInteger(backup?.saved_at) && backup.saved_at > 0
  if (backup?.format !== 'freetvbox-backup' || !dated) throw new Error(NOT_A_BACKUP)
  return backup.saved_at
}

const parsed = (text) => {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}

const dateText = (epochSeconds) => new Date(epochSeconds * 1000)
  .toLocaleDateString('en-AU', {day: 'numeric', month: 'long'}).replace(' ', '\u00a0')
