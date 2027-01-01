export const HOOK_PATH = '/root/freetvbox/hook.so'
export const LINK_LOCAL_PREFIX = '169.254'

export const NO_MEMORY_SETTING = 'The boot settings of this box have no memory setting ' +
  '(MEMCONFIG), so Freetvbox can\'t be installed on it yet.'

export const SETTING_NOT_USED = 'Freetvbox can\'t go on this box yet (MEMCONFIG boot setting).'

export const installedMemconfig = ({original}) => [
  stripOurTokens(original),
  'runlevel=9',
  `LD_PRELOAD=${HOOK_PATH}`,
].join(' ')

export const hookProbeMemconfig = ({original}) =>
  [stripOurTokens(original), `LD_PRELOAD=${HOOK_PATH}`].join(' ')

export const stripOurTokens = (memconfig) => memconfig
  .split(/\s+/)
  .filter(Boolean)
  .filter((token) => !isOurToken(token))
  .join(' ')

export const hasOurTokens = (memconfig) => memconfig.split(/\s+/).some(isOurToken)

export const skipsMemorySetting = (cmdline = '') => Boolean(cmdline.trim()) &&
  !cmdline.includes(`LD_PRELOAD=${HOOK_PATH}`) &&
  !MEMORY_WORDS.every((word) => word.test(cmdline))

export const isOriginalOf = ({original, current}) => Boolean(original) &&
  !validateOriginal(original) && !hasOurTokens(original) &&
  current.every((value) => stripOurTokens(value ?? '') === original)

export const fallbackAddressOf = (mac) => {
  const bytes = mac.split(':').map((part) => parseInt(part, 16))
  if (bytes.length !== 6 || bytes.some((byte) => Number.isNaN(byte))) {
    throw new Error(`"${mac}" is not a MAC address.`)
  }
  const third = Math.min(Math.max(bytes[4], 1), 254)
  const fourth = Math.min(Math.max(bytes[5], 1), 254)
  return `${LINK_LOCAL_PREFIX}.${third}.${fourth}`
}

export const validateOriginal = (memconfig) => {
  if (!memconfig) return NO_MEMORY_SETTING
  if (!/vmalloc=/.test(memconfig) || !/bmem=/.test(memconfig)) {
    return `MEMCONFIG has an unusual value ("${memconfig}"), so the installer did not change it.`
  }
  if (/['\n]/.test(memconfig)) {
    return 'MEMCONFIG has a quote or a line break, so the installer did not change it.'
  }
  return null
}

const MEMORY_WORDS = [/(^|\s)vmalloc=/i, /(^|\s)bmem=/i]

const OUR_TOKEN_PATTERNS = [/^ip=/, /^runlevel=/, /^LD_PRELOAD=/]

const isOurToken = (token) => OUR_TOKEN_PATTERNS.some((pattern) => pattern.test(token))
