import {REPAIR_LABEL} from './ownership.js'
import {BRING_IN_TITLE} from './source-choice.js'

export const SCAN_PATH = 'Settings › Channels › Add channels › Scan for channels'
export const READY_WITHOUT_TV = 'Freetvbox is ready, without TV channels'
export const SCAN_LATER = `When you connect an aerial, choose ${SCAN_PATH} on the TV.`
export const TV_NOT_TESTED_YET = 'TV hasn’t been tested on this version of the box. If it doesn’t work ' +
  'after the scan, uninstall Freetvbox to go back to the Fetch software.'
export const IMPORT_NEEDS_SCAN = 'Recordings and settings can come in only after a channel scan.'
export const BRING_IN_AFTER_SCAN = `${IMPORT_NEEDS_SCAN} After the ` +
  `scan, open this installer again, choose “${REPAIR_LABEL}”, then “${BRING_IN_TITLE}”.`
export const RESTORE_FILE_AFTER_SCAN = 'After the scan, restore your backup file in the web app: ' +
  'Settings › System › Back up and restore.'
export const withoutTvLines = ({isWithoutTv, waitsForImport, fileWaits, needsTvTest}) => [
  isWithoutTv && {title: 'TV channels', text: SCAN_LATER},
  isWithoutTv && waitsForImport && {title: 'Recordings and settings',
    text: fileWaits ? RESTORE_FILE_AFTER_SCAN : BRING_IN_AFTER_SCAN},
  needsTvTest && {title: 'TV isn’t tested', text: TV_NOT_TESTED_YET},
].filter(Boolean)

export const NO_CHANNELS_YET = 'The box has no TV channels yet.'
export const SCAN_FIRST = `On the TV, choose ${SCAN_PATH}. Then try again.`
export const SCAN_THEN_NEXT = `On the TV, choose ${SCAN_PATH}. Then click Next.`
