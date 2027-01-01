import {REPAIR_LABEL} from './ownership.js'
import {BRING_IN_TITLE, hasSourceToOffer} from './source-choice.js'
import {SCAN_LATER, inTheTerminal} from './scan-words.js'

export const TV_CHOICE_TITLE = 'TV channels'
export const FIND_TV = 'find-tv'
export const WITHOUT_TV = 'without-tv'
export const TV_CHOICES = [
  {id: FIND_TV, title: 'Find my TV channels', detail: 'Takes 2 to 5 minutes. The aerial cable has to be in ' +
    'the RF IN socket on the back of the box.'},
  {id: WITHOUT_TV, title: 'Install without TV channels', detail: 'No aerial, or not yet. Games, videos on USB ' +
    'and the internet radio and TV streams you add work.'}
]
export const NEEDS_TV_FIRST = 'Needs TV channels first.'
export const CHOSE_WITHOUT_TV = 'You chose to install without TV channels.'
export const UNTESTED_WITHOUT_TV = 'Freetvbox hasn’t been tested on this version of the box. Without TV ' +
  'channels, the installer can check only that a video plays. If TV doesn’t work after a scan, uninstall Freetvbox.'

export const offersTvChoice = ({hasChannels = null, isInstalled = false}) => !(hasChannels ?? isInstalled)

const IN_THE_APP = `Then open this installer again, choose “${REPAIR_LABEL}”, then “${BRING_IN_TITLE}”.`
export const IN_THE_TERMINAL = `Then ${inTheTerminal('<address>')}.`

export const withoutTvNote = ({sources, source, bringIn = IN_THE_APP, isStayingSaid = false}) => {
  const waits = hasSourceToOffer(sources) || sources.isUnread || sources.isFetchUnread
  return [
    [waits && !isStayingSaid && stayingWords(sources), SCAN_LATER, waits && bringIn].filter(Boolean).join(' '),
    `${source === 'file' && sources.file ? 'Restore your backup file'
      : 'If you have a Freetvbox backup file, restore it'} after the scan in the web app: ` +
      'Settings › System › Back up and restore.'
  ]
}

const stayingWords = ({lastInstall, isUnread}) => lastInstall || isUnread
  ? 'Your recordings and settings stay where they are.'
  : 'Your Fetch recordings and settings stay on the hard drive.'
