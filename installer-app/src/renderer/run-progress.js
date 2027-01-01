import {CLEAR_FETCH_SECONDS, INSTALL_SECONDS, INSTALL_SECONDS_WITHOUT_TV, UNINSTALL_SECONDS, roundedMinutes} from '../../../installer/src/phases.js'

export const PHASE_PLANS = {
  install: {seconds: INSTALL_SECONDS,
    slowSeconds: [180, 600, 150, 900, 900, 300, 1200, 150]},
  'install-without-tv': {seconds: INSTALL_SECONDS_WITHOUT_TV,
    slowSeconds: [180, 600, 150, 900, 900, 300, 1200, 150]},
  uninstall: {seconds: UNINSTALL_SECONDS, slowSeconds: null},
  'clear-fetch': {seconds: CLEAR_FETCH_SECONDS, slowSeconds: null, usual: 'Usually a few minutes'},
}

export const LONGEST_NAME = 44
export const QUIET_SECONDS = 20
const MOST_WITHOUT_NEWS = 0.9
const SEARCH_SHARE = 0.75
const LOOK_SHARES = {first: [0, 0.4], again: [0.4, 0.7], alone: [0.7, SEARCH_SHARE]}
const ALMOST_DONE_SECONDS = 120
const INSTALLS = ['install', 'update', 'repair']

export const planOf = (action, {skipsTv = false} = {}) => INSTALLS.includes(action)
  ? PHASE_PLANS[skipsTv ? 'install-without-tv' : 'install'] : PHASE_PLANS[action] ?? null

export const isInstallPlan = (plan) =>
  [PHASE_PLANS.install, PHASE_PLANS['install-without-tv']].includes(plan)

export const knownShare = ({index, event}) => {
  if (!event) return null
  const {kind, stage, bytes, total, checked, done} = event
  if (kind === 'signal-search') {
    const [from, to] = LOOK_SHARES[stage] ?? LOOK_SHARES.first
    return from + (to - from) * ratio(checked, total)
  }
  if (kind === 'channels') return SEARCH_SHARE + (1 - SEARCH_SHARE) * ratio(done, total)
  if (['import', 'clear'].includes(kind)) return ratio(done, total)
  return index === COPY_PHASE && Number.isFinite(bytes) ? ratio(bytes, total) : null
}

export const progressAt = ({plan, index, event, secondsInPhase, before = 0}) => {
  const {seconds} = plan
  const total = sumOf(seconds)
  const expected = seconds[index] ?? 0
  const share = knownShare({index, event}) ??
    Math.min(MOST_WITHOUT_NEWS, secondsInPhase / Math.max(expected, 1))
  const reached = (sumOf(seconds.slice(0, index)) + expected * share) / total
  const overall = Math.min(1, Math.max(before, reached))
  return {overall, secondsLeft: total * (1 - overall)}
}

export const timeWords = (secondsLeft) => secondsLeft < ALMOST_DONE_SECONDS ? 'Almost done'
  : `Usually about ${roundedMinutes(secondsLeft)} minutes left`

export const isSlow = ({plan, index, secondsInPhase}) =>
  secondsInPhase > (plan?.slowSeconds?.[index] ?? Infinity)

export const quietWords = ({quietSeconds, secondsInPhase}) => {
  if (quietSeconds < QUIET_SECONDS) return ''
  const minutes = Math.floor(secondsInPhase / 60)
  if (!minutes) return 'Still working'
  return `Still working, ${minutes} minute${minutes === 1 ? '' : 's'} on this step`
}

export const cutMiddle = (text, longest = LONGEST_NAME) => {
  if (text.length <= longest) return text
  const end = Math.ceil((longest - 1) * 0.6)
  return `${text.slice(0, longest - 1 - end)}…${text.slice(-end)}`
}

export const liveWords = ({event, channel = null}) => {
  if (!event) return null
  const {kind, stage, file, bytes, total, checked, found, channels = [], done} = event
  if (kind === 'signal-search') {
    return {main: LATER_LOOKS[stage] ?? `Frequency ${checked} of ${total}`, side: `Signal on ${found} so far`}
  }
  if (kind === 'channels') {
    return {main: channel ? `Found ${cutMiddle(channel)}` : `Reading frequency ${
      Math.min(done + 1, total)} of ${total}`,
    side: channels.length ? `${channels.length} channel${channels.length === 1 ? '' : 's'} so far` : ''}
  }
  if (kind === 'import') return {main: `Recording ${done} of ${total}`, side: ''}
  if (kind === 'clear') return {main: `${done} of ${total} deleted`, side: `${event.freed} back`}
  if (!file) return null
  return {main: cutMiddle(file.replace(BOX_FOLDER, '')), side: `${megabytes(bytes)} of ${megabytes(total)} MB`}
}

export const createNameQueue = () => {
  const state = {taken: 0, names: [], shown: null}
  return {
    add: (names = []) => { state.names = names },
    next: () => {
      const {length} = state.names
      if (state.taken < length) state.shown = state.names[state.taken++]
      return state.shown
    }
  }
}

const LATER_LOOKS = {again: 'Checking the empty frequencies again',
  alone: 'Checking the weak frequencies again'}
const COPY_PHASE = 1
const BOX_FOLDER = /^\/(tmp\/sda1|root)\//

const ratio = (part, whole) => whole > 0 ? Math.min(1, Math.max(0, part / whole)) : 0

const sumOf = (numbers) => numbers.reduce((sum, number) => sum + number, 0)

const megabytes = (bytes) => Math.round(bytes / 1e6)
