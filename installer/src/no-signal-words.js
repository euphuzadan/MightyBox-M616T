import {IMPORT_NEEDS_SCAN, SCAN_PATH} from './scan-words.js'

export const NO_SIGNAL = 'no-signal'
export const NO_SIGNAL_ANSWERS = {again: 'again', continue: 'continue', stop: 'stop'}
export const NO_SIGNAL_TITLE = 'No TV signal'
export const CHECK_AERIAL = 'Check that the aerial cable is in the RF IN socket on the back of the box ' +
  'and in the wall. Then try again.'
export const WITHOUT_TV_WORKS = 'Games, videos on USB and the internet radio and TV streams you add work ' +
  'without an aerial. ' +
  `When you connect an aerial, choose ${SCAN_PATH} on the TV.`
export const CHANNELS_STAY = 'Your channels, recordings and settings stay as they are.'
export const IMPORT_LATER = `${IMPORT_NEEDS_SCAN} Until then they stay where they are.`
export const BACK_TO_FETCH_LABEL = 'Go back to Fetch'
export const TV_UNTESTED = 'Freetvbox hasn’t been tested on this version of the box. Without a signal, ' +
  'the installer can check only that a video plays. To leave the box as it was, click ' +
  `${BACK_TO_FETCH_LABEL}. If you continue and TV doesn’t work later, uninstall Freetvbox.`

export const noSignalPage = ({channels, isTrial = false, waitsForImport = false}) => ({
  title: NO_SIGNAL_TITLE,
  isTrial,
  isRepair: channels > 0,
  message: CHECK_AERIAL,
  without: channels ? CHANNELS_STAY : WITHOUT_TV_WORKS,
  later: !channels && waitsForImport ? IMPORT_LATER : null,
  untested: isTrial ? TV_UNTESTED : null,
  backLabel: isTrial ? BACK_TO_FETCH_LABEL : null,
  continueLabel: channels ? 'Continue without a signal' : 'Continue without TV',
})

export const signalPageText = ({title, message, without, later, untested, continueLabel}) =>
  [`${title}. ${message}`, `${continueLabel}: ${without}`, later, untested?.replace(', click ', ', choose ')]
    .filter(Boolean)
