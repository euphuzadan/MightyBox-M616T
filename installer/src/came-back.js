import {BRING_IN_TITLE, SOME_UNREAD, chosenInstall, countWords, hasFetchSettings, installsIn} from './source-choice.js'
import {REPAIR_LABEL} from './ownership.js'
import {missingItems as itemsOf} from './not-restored.js'

export const cameBackOf = ({across, channels = null}) => {
  if (!across) return null
  const {sources, answers} = across
  const hadFreetvbox = Boolean(!sources.isLater && (sources.lastInstall || answers.source === 'file'))
  return {
    isBack: hadFreetvbox,
    cameBack: broughtLines({across, channels}),
    missing: missingItems(across),
    setAgain: hadFreetvbox ? setAgainItems(across) : [],
    onDrive: leftLines({across, isOnComputer: false}),
    onComputer: leftLines({across, isOnComputer: true}),
    mustRestart: across.isRestartLeft === true,
    later: [false, true].some((isOnComputer) => leftLines({across, isOnComputer}).length)
      ? BRING_IN_LATER : null,
  }
}

export const SCAN_AGAIN = 'On the TV, choose Settings › Channels › Add channels › Scan for ' +
  'channels, then add them again.'

export const isBackInPart = (across) => Boolean(across?.isBack && across.missing.length)

export const readyTitle = (across) => isBackInPart(across)
  ? 'Freetvbox is ready, but some things didn’t come back' : 'Freetvbox is ready'

export const hasMissingChannels = (missing) => missing.some(({isChannel}) => isChannel)

const broughtLines = ({across: {kept, file, fetch}, channels}) => {
  const done = fetch?.done ?? {}
  const restored = [kept, file].find(({brought, settings}) => brought && settings)
  const settingsWords = kept.isRest ? 'what didn’t come back last time' : 'settings'
  const favourites = restored?.favourites ?? done.favourites
  const series = restored?.rules ?? done.series
  return [
    sentence([channels !== null && countWords(channels, 'TV channel'),
      kept.recordings && countWords(kept.recordings, 'Freetvbox recording'),
      done.recordings && countWords(done.recordings, 'Fetch recording')]),
    sentence([restored && settingsWords, favourites && countWords(favourites, 'favourite channel'),
      series && countWords(series, 'series recording'),
      done.settings && 'subtitle and picture settings', done.parental && 'parental lock']),
  ].filter(Boolean)
}

const missingItems = ({sources, answers, kept, file, fetch, isUnread}) => [
  isUnread && {text: SOME_UNREAD},
  ...lastInstallProblems({sources, answers, kept}),
  file.failed && {text: 'The settings in the backup file. Restore the file in the web app: ' +
    'Settings › System › Back up and restore.'},
  ...[kept, file].flatMap(({missing}) => itemsOf(missing)),
  ...fetchProblems(fetch),
].filter(Boolean)

const lastInstallProblems = ({sources, answers, kept: {lost}}) => {
  const install = chosenInstall({sources, source: answers.source})
  const place = install?.isOnComputer ? 'on this computer' : 'on the hard drive'
  return [
    lost?.recordings > 0 &&
      {text: `${countWords(lost.recordings, 'Freetvbox recording')}, still on the hard drive.`},
    lost?.settings && {text: `The settings from ${install.words}, still ${place}.`},
  ]
}

const fetchProblems = (fetch) => {
  if (!fetch) return []
  const {done, plan} = fetch
  const lostSeries = plan.series.filter(({reason}) => reason === 'no-channel')
  const lostFavourites = plan.favourites.filter(({channel}) => !channel).length
  const wantsLock = plan.parental && plan.parental.reason !== 'kept'
  return [
    done.notMoved > 0 && {text: `${countWords(done.notMoved, 'Fetch recording')}, still on the ` +
      'hard drive.'},
    ...itemsOf({renamed: done.nameless}),
    ...lostSeries.map(({name}) => ({isChannel: true,
      text: `The series recording “${name}”, because its channel wasn’t found.`})),
    lostFavourites > 0 && {isChannel: true, text: lostFavourites === 1
      ? '1 favourite channel, because it wasn’t found.'
      : `${lostFavourites} favourite channels, because they weren’t found.`},
    wantsLock && !done.parental && {text: 'The parental lock. Set it again on the TV: Settings › ' +
      'System › Parental controls.'},
  ]
}

const setAgainItems = ({fetch}) => [
  !fetch?.done.parental && {title: 'Parental lock and Settings PIN',
    place: 'Settings › System › Parental controls'},
  {title: 'Phones and computers', place: 'Settings › Network › Web app'},
  {title: 'Bluetooth remote', place: 'Settings › Power and remote'},
  {title: 'Away from home', place: 'Settings › Network › Away from home'},
].filter(Boolean)

const leftLines = ({across: {answers, sources, kept}, isOnComputer}) => {
  const {lastInstall, fetch} = sources
  const installs = installsIn(sources)
    .filter((install) => Boolean(install.isOnComputer) === isOnComputer)
  return [
    !isOnComputer && lastInstall && answers['restore-recordings'] === false &&
      `${countWords(lastInstall.recordings, 'Freetvbox recording')}.`,
    !isOnComputer && fetch && answers['import-recordings'] === false &&
      `${countWords(fetch.recordings, 'Fetch recording')}.`,
    ...installs.filter(({key}) => key !== answers.source).map(({isRest, words}) => isRest
      ? `What didn’t come back from ${words}.`
      : `Your settings from ${words}. Freetvbox isn’t using them.`),
    ...installs.filter(({key}) => key === answers.source && kept.isKept && itemsOf(kept.missing).length > 0)
      .map(({words}) => `What didn’t come back from ${words}.`),
    !isOnComputer && answers.source !== 'fetch' && hasFetchSettings({fetch}) &&
      'Your Fetch settings. Freetvbox isn’t using them.',
  ].filter(Boolean)
}

const BRING_IN_LATER = `To bring any of it in later, choose “${REPAIR_LABEL}” in this installer, ` +
  `then “${BRING_IN_TITLE}”.`

const sentence = (parts) => {
  const words = parts.filter(Boolean)
  if (!words.length) return ''
  const text = words.length > 1 ? `${words.slice(0, -1).join(', ')} and ${words.at(-1)}` : words[0]
  return `${text[0].toUpperCase()}${text.slice(1)}.`
}
