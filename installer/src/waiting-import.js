import {TICK_KEYS, isInstallKey} from './source-choice.js'

export const isWaitingForChannels = (chosen) => {
  const {answers} = chosen ?? {}
  if (!answers) return false
  return isFileWaiting(chosen) || hasRecordingsToBring(chosen)
}

export const waitingImport = (chosen) => ({
  waitsForImport: isWaitingForChannels(chosen),
  recordingsWait: Boolean(chosen?.answers) && hasRecordingsToBring(chosen),
  fileWaits: isFileWaiting(chosen)
})

const isFileWaiting = (chosen) => chosen?.answers?.source === 'file' || Boolean(chosen?.isFileGone)

const hasRecordingsToBring = ({answers, sources}) => Boolean(sources?.isUnread || sources?.isFetchUnread) ||
  isInstallKey(answers.source) || TICK_KEYS.some((key) => answers[key] === true)
