export const SOURCE_KEYS = ['last-install', 'file', 'fresh', 'fetch']
const EARLIER = /^earlier-\d+$/
export const isInstallKey = (source) => source === 'last-install' || EARLIER.test(source)
export const installsIn = ({lastInstall}) => !lastInstall?.hasSettings ? []
  : [{...lastInstall, key: 'last-install', words: 'your last install'},
    ...(lastInstall.earlier ?? []).map((install) => ({...install, key: `earlier-${install.id}`,
      isLater: install.id > lastInstall.id})).map((install) => ({...install,
      words: `${install.isLater ? 'a later' : 'an earlier'} install, ${install.savedOn}`}))]
export const chosenInstall = ({sources, source}) => installsIn(sources).find(({key}) => key === source)

export const FETCH_SETTING_KEYS = ['import-series', 'import-favourites', 'import-settings',
  'import-parental']
export const TICK_KEYS = ['restore-recordings', 'import-recordings', ...FETCH_SETTING_KEYS]

export const FETCH_TITLE = 'Bring across from Fetch'
export const RECORDINGS_TITLE = 'Which recordings do you want on the TV?'
export const SOURCE_TITLE = 'Where should your settings come from?'
export const BRING_IN_TITLE = 'Bring in recordings or settings'
export const RESTART_NOTE = 'If settings change, the box restarts at the end, so wait until ' +
  'nothing’s recording.'
export const OTHERS_STAY = 'Choose one. The others aren’t deleted.'
export const FILE_QUESTION = 'Have a Freetvbox backup file?'
export const FILE_CONTENTS = 'It has settings, favourites and series recordings. It doesn’t have ' +
  'recordings.'
export const LOCK_AGAIN = 'If you used a parental lock or Settings PIN, set it again on the TV.'

export const hasOwnSettings = ({isInstalled, isSettled}) => Boolean(isInstalled && isSettled)

export const firstSource = ({lastInstall, fetch, file, isInstalled, isLater, isSettled}) => {
  if (isLater || hasOwnSettings({isInstalled, isSettled})) return 'fresh'
  if (lastInstall?.hasSettings) return 'last-install'
  if (lastInstall && isInstalled) return 'fresh'
  if (hasFetchSettings({fetch})) return 'fetch'
  return file ? 'file' : 'fresh'
}

export const firstTicks = ({fetch}) => fetch?.ownFavourites > 0 ? {'import-favourites': false} : {}

export const hasSourceToOffer = (sources) => Boolean(sources.lastInstall || sources.fetch)

export const hasSourceChoice = ({lastInstall, file, isLater}) =>
  Boolean(isLater || lastInstall || file)

export const recordingRows = ({lastInstall, fetch}) => [
  lastInstall?.recordings > 0 && {key: 'restore-recordings',
    title: countWords(lastInstall.recordings, 'Freetvbox recording')},
  fetch?.recordings > 0 && {key: 'import-recordings',
    title: countWords(fetch.recordings, 'Fetch recording')}
].filter(Boolean)

export const fetchSettingRows = ({fetch}) => !fetch ? [] : [
  fetch.series > 0 && {key: 'import-series', title: countWords(fetch.series, 'series recording')},
  fetch.favourites > 0 && {key: 'import-favourites',
    title: countWords(fetch.favourites, 'favourite channel'),
    ...(fetch.ownFavourites > 0 && {detail: `They replace the ${
      countWords(fetch.ownFavourites, 'favourite')} that ${
      fetch.ownFavourites === 1 ? 'is' : 'are'} on the box.`})},
  fetch.hasSettings && {key: 'import-settings', title: 'Subtitle and picture settings'},
  fetch.hasParentalLock && {key: 'import-parental', title: 'Parental lock',
    detail: 'Uses your Fetch PIN and rating limit.', ifForgotten: 'you’ve forgotten the PIN.'}
].filter(Boolean)

export const sourceRows = ({lastInstall, fetch, file, isInstalled, isLater}) => [
  ...installsIn({lastInstall}).map(({key, isLater: isNewer, isRest, isOnComputer, savedOn}) => ({id: key,
    title: key === 'last-install' ? 'Your last install' : isNewer ? 'A later install' : 'An earlier install',
    detail: `${isRest ? 'What didn’t come back last time, from'
      : 'Your Freetvbox settings as they were on'} ${savedOn}.` +
      `${isOnComputer ? ' They’re on this computer.' : ''}`})),
  !isLater && {id: 'file', title: 'A backup file',
    detail: file ? `Saved on ${file.savedOn}.` : 'A file you saved from the Freetvbox web app.',
    warning: isOlderFile({file, lastInstall}) ? 'Older than your last install.' : ''},
  isInstalled
    ? {id: 'fresh', title: 'The settings on the box', detail: 'They stay as they are now.'}
    : {id: 'fresh', title: 'Start fresh',
      detail: 'No favourites or series recordings. You set up Freetvbox again on the TV.'},
  hasFetchSettings({fetch}) && {id: 'fetch', title: 'Fetch',
    detail: 'What you’d set up on the Fetch software.'}
].filter(Boolean)

export const hasFetchSettings = (sources) => fetchSettingRows(sources).length > 0

export const isOlderFile = ({file, lastInstall}) =>
  Boolean(file && lastInstall && file.savedAt < lastInstall.savedAt)

export const isFileMissing = ({sources, source}) =>
  Boolean(sources) && source === 'file' && !sources.file

export const SOME_UNREAD = 'Some recordings or settings on the hard drive couldn’t be read. ' +
  'They stay where they are.'

export const FETCH_UNREAD = 'Some Fetch recordings or settings on the hard drive couldn’t be read. ' +
  'Nothing was deleted. You can install now and try to bring them in later.'

export const isFetchAllUnread = (sources) =>
  Boolean(sources.isFetchUnread && !sources.isUnread && !hasSourceToOffer(sources))

export const nothingLeft = ({isFetchUnread}) => isFetchUnread ? SOME_UNREAD
  : 'There’s nothing left to bring in.'

export const nothingToBring = ({isUnread, isFetchUnread, isInstalled}) => {
  if (isFetchUnread && !isUnread) return FETCH_UNREAD
  if (isUnread) {
    return 'Your recordings and settings are safe on the hard drive, but the installer couldn’t ' +
      'read them just now. Go back and choose the box again to try once more. Or install now and ' +
      'bring them in later.'
  }
  if (isInstalled) return 'The recordings and settings on the box stay as they are.'
  return 'There’s nothing on the hard drive to bring across, so Freetvbox starts with your TV ' +
    'channels and no recordings.'
}

export const answersFor = ({sources, source, ticks = {}}) => {
  const rows = [...recordingRows(sources), ...(source === 'fetch' ? fetchSettingRows(sources) : [])]
  return {source, ...Object.fromEntries(rows.map(({key}) => [key, ticks[key] !== false]))}
}

export const onlyAgreed = (answers) =>
  Object.fromEntries(TICK_KEYS.map((key) => [key, answers[key] === true]))

export const areSettingsBack = ({sources, unfinished}) => Boolean(sources?.isInstalled) && !sources.isLater &&
  Boolean(unfinished?.settingsCame ?? sources.isSettled)

export const choicesOfLastTime = ({sources, unfinished}) => {
  const answers = answersOf(unfinished?.answers)
  if (!answers) return {ticks: {}, source: null}
  const {source: given, ...ticks} = answers
  const source = sameInstall({sources, source: given, installId: unfinished.installId})
  if (areSettingsBack({sources, unfinished})) return {ticks, source: 'fresh'}
  const isThere = hasSourceChoice(sources) &&
    sourceRows(sources).some(({id}) => id === source) && !isFileMissing({sources, source})
  return {ticks, source: isThere ? source : null}
}

export const sameInstall = ({sources, source, installId}) => !installId || !isInstallKey(source) ? source
  : installsIn(sources).find(({id}) => id === installId)?.key ?? null

export const answersOf = (answers) => {
  const isGood = SOURCE_KEYS.includes(answers?.source) || EARLIER.test(answers?.source)
  if (!isGood) return null
  const allowed = answers.source === 'fetch' ? TICK_KEYS
    : TICK_KEYS.filter((key) => !FETCH_SETTING_KEYS.includes(key))
  return {source: answers.source, ...Object.fromEntries(allowed
    .filter((key) => typeof answers[key] === 'boolean').map((key) => [key, answers[key]]))}
}

export const sourceNote = ({sources, source, ticks = {}}) =>
  isInstallKey(source) ? installNote({...sources, install: chosenInstall({sources, source})})
    : SOURCE_NOTES[source]({...sources, ticks})

const installNote = ({install, isInstalled}) => ({lines: install.isRest
  ? ['It will be added to the settings that are on the box.']
  : [isInstalled && 'They replace the settings, favourites and remote buttons that are on the box.',
    LOCK_AGAIN].filter(Boolean)})

const SOURCE_NOTES = {
  file: ({file, lastInstall}) => {
    if (!file) return {lines: ['Choose your backup file first, then click Install.']}
    if (!isOlderFile({file, lastInstall})) {
      return {lines: [LOCK_AGAIN]}
    }
    return {kind: 'warning', lines: [`Changes you made after ${file.savedOn} aren’t in ` +
      'this file.', LOCK_AGAIN]}
  },
  fresh: (sources) => ({lines: [oldSettingsLine(sources), tickedLine(sources)].filter(Boolean)}),
  fetch: ({fetch, lastInstall, ticks}) => ({lines: lastInstall &&
    !(fetch.hasParentalLock && ticks['import-parental'] !== false) ? [LOCK_AGAIN] : []})
}

const tickedLine = (sources) => recordingRows(sources).some(({key}) => sources.ticks[key] !== false)
  ? 'The recordings you ticked will still be on the TV.' : ''

const oldSettingsLine = ({lastInstall, fetch, isInstalled}) => {
  const isOnDrive = lastInstall?.hasSettings && !lastInstall.isOnComputer
  const others = [isOnDrive && 'Freetvbox', hasFetchSettings({fetch}) && 'Fetch'].filter(Boolean)
  const onDrive = others.length &&
    `Your old ${others.join(' and ')} settings stay on the hard drive`
  const onComputer = lastInstall?.isOnComputer && (onDrive
    ? 'your old Freetvbox settings stay on this computer'
    : 'Your old Freetvbox settings stay on this computer')
  const places = [onDrive, onComputer].filter(Boolean)
  if (places.length) return `${places.join(', and ')}, but Freetvbox won’t use them.`
  return isInstalled ? '' : 'Freetvbox starts with your TV channels only.'
}

export const countWords = (count, noun) => `${count} ${noun}${count === 1 ? '' : 's'}`
