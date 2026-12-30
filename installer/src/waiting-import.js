import {TICK_KEYS, isInstallKey} from './source-choice.js'

export const isWaitingForChannels = (chosen) => {
  const {answers} = chosen ?? {}
  if (!answers) return false
  return isInstallKey(answers.source) || answers.source === 'file' ||
    TICK_KEYS.some((key) => answers[key] === true)
}
