import {DATA_DIR} from './box.js'
import {SNAPSHOT_DIR, TEXT_FILES} from './fetch-sources.js'
import {firstReadable} from './readable-files.js'

export const FETCH_RATING_LIMITS = {20: 'g', 40: 'pg', 60: 'm', 65: 'ma15'}
export const FETCH_RATING_OFF = 70
export const LIMIT_WORDS = {g: 'G and below', pg: 'PG and below', m: 'M and below',
  ma15: 'MA15+ and below'}
export const LOCK_FILE = `${DATA_DIR}/settings-lock`
export const BOX_PATHS = {
  userEnvFiles: [TEXT_FILES.userEnv, `${SNAPSHOT_DIR}/user_env.txt`],
  lockFile: LOCK_FILE,
  curl: `/sbin/chroot ${DATA_DIR}/alpine /usr/bin/curl -sS --max-time 10`,
  api: 'http://127.0.0.1:9990',
}

export const parentalPlan = ({localSettings = {}, status = {}}) => {
  const level = Number(localSettings.STB_RATING)
  const limit = FETCH_RATING_LIMITS[level]
  const skip = (reason) => ({action: 'skip', reason, level, limit: limit || null})
  if (!limit) return skip(fetchOffReason(localSettings.STB_RATING, level))
  if (!status.fetchPin) return skip('no-pin')
  if (status.freetvboxPin) return skip('kept')
  if (!status.answered) return skip('unreachable')
  return {action: 'import', reason: 'on', level, limit}
}

export const parentalSummary = (plan) => {
  if (!plan) return 'left out'
  if (plan.action === 'import') return `import from Fetch (rating limit ${limitWords(plan)})`
  return {
    off: 'off on Fetch, not imported',
    missing: 'no Fetch parental level found, not imported',
    unknown: `Fetch level ${plan.level} not recognised, not imported`,
    'no-pin': 'no Fetch PIN found, not imported',
    kept: 'Freetvbox PIN already set, not changed',
    unreachable: 'no reply from the TV menu, not imported. Show the Freetvbox menu ' +
      'on the TV, then run "freetvbox import-fetch" again',
  }[plan.reason]
}

export const parentalOutcomeText = ({plan, outcome}) => ({
  imported: `Parental lock: imported from Fetch (rating limit ${limitWords(plan)})`,
  kept: 'Parental lock: Freetvbox PIN already set, not changed',
  'limit-failed': 'Parental lock: the Fetch PIN is set, but the rating limit did not save. ' +
    'Set it in Settings, Parental controls',
  failed: 'Parental lock: not imported; the TV menu did not save the PIN',
}[outcome])

export const parentalStatusCommand = (paths = BOX_PATHS) =>
  `${userEnvText(paths)} | grep -qE '"pin" *: *"[0-9]{4}"' && echo FETCH_PIN_FOUND; ` +
  `[ -s ${paths.lockFile} ] && echo FREETVBOX_PIN_FILE; ` +
  `${paths.curl} ${paths.api}/settings-lock 2>/dev/null; echo`

export const readParentalStatus = async ({shell, paths = BOX_PATHS}) => {
  const {output} = await shell.run(parentalStatusCommand(paths))
  const lock = output.match(/\{"on":(true|false)[^}]*\}/)
  return {
    fetchPin: output.includes('FETCH_PIN_FOUND'),
    freetvboxPin: output.includes('FREETVBOX_PIN_FILE') || lock?.[1] === 'true',
    answered: Boolean(lock),
  }
}

export const importParentalCommand = ({limit, paths = BOX_PATHS}) =>
  `if [ -s ${paths.lockFile} ]; then echo FREETVBOX_PIN_FILE; else ` +
  `${userEnvText(paths)} | ${pinBodyScript('')} | ` +
  `${paths.curl} -X PUT --data-binary @- ${paths.api}/settings-lock; echo; ` +
  `${userEnvText(paths)} | ${pinBodyScript(`,"rating_limit":"${limit}"`)} | ` +
  `${paths.curl} -X PATCH --data-binary @- ${paths.api}/parental; echo; fi`

export const importParentalLock = async ({shell, plan, paths = BOX_PATHS}) => {
  if (!FETCH_RATING_LIMITS[plan.level]) throw new Error('No Fetch rating limit to import.')
  const {output} = await shell.run(importParentalCommand({limit: plan.limit, paths}))
  if (output.includes('FREETVBOX_PIN_FILE')) return 'kept'
  if (!/"on":true/.test(output)) return 'failed'
  return output.includes(`"rating_limit":"${plan.limit}"`) ? 'imported' : 'limit-failed'
}

const fetchOffReason = (raw, level) => {
  if (raw === undefined || raw === null || raw === '') return 'missing'
  return level >= FETCH_RATING_OFF ? 'off' : 'unknown'
}

const userEnvText = ({userEnvFiles}) =>
  firstReadable(userEnvFiles)

const pinBodyScript = (extra) =>
  `sed -n 's/.*"pin" *: *"\\([0-9][0-9][0-9][0-9]\\)".*/{"pin":"\\1"${extra}}/p'`

const limitWords = (plan) => LIMIT_WORDS[plan.limit]
