import {readFetchSources, snapshotFetchData, SNAPSHOT_DIR} from './fetch-sources.js'
import {channelIndex, guideTitlesOf, uriPrefixesOf} from './fetch-channels.js'
import {readFetchLibrary, importPlan, importedFileNamesOf, importRecordings, relinkPlan,
  relinkEntries, readProgressKeys, linkOf} from './fetch-recordings.js'
import {DATA_DIR} from './box.js'
import {assertChannelsComplete, countChannels} from './tvheadend.js'
import {NO_CHANNELS_YET, SCAN_FIRST} from './scan-words.js'
import {withAdvice} from './ui.js'
import {isSettingReadable} from './waiting-settings.js'
import {seriesPlan, createSeriesRules} from './fetch-series.js'
import {favouritesPlan, favouritesText, readFavourites, writeFavourites, fetchFavouriteWords,
  FAVOURITES_FILE} from './fetch-favourites.js'
import {settingsPlan, mergedSettings, readSettings, writeSettings, timezoneOf,
  RESOLUTION_NAMES, SETTINGS_FILE} from './fetch-settings.js'
import {parentalPlan, parentalSummary, parentalOutcomeText, readParentalStatus,
  importParentalLock, LIMIT_WORDS} from './fetch-parental.js'

export {snapshotFetchData, SNAPSHOT_DIR}

export const INSTALL_IMPORT_MARKER = `${DATA_DIR}/fetch-import.done`

export const installImportDone = async ({shell}) =>
  (await shell.run(`[ -e ${INSTALL_IMPORT_MARKER} ] && echo DONE`)).output.includes('DONE')

export const markInstallImportDone = ({shell}) =>
  shell.run(`date > ${INSTALL_IMPORT_MARKER} && sync`)

const readOffered = async ({shell}) =>
  (await shell.run(`cat ${DATA_DIR}/channel-scan.offered 2>/dev/null`)).output || ''

export const planFetchImport = async ({shell, client, includeDeleted = false}) => {
  await requireChannels({client})
  await assertChannelsComplete({client, offered: await readOffered({shell})}).catch((error) => {
    throw withAdvice(new Error(`The Fetch import needs every channel first. ${error.message}`),
      'Run "freetvbox install" again to rescan the channels, then import from Fetch.')
  })
  const sources = await readFetchSources({shell})
  const context = await loadImportContext({client, dvb: sources.dvb})
  const library = await readFetchLibrary({shell, sources})
  const recordings = importPlan({recordings: library.recordings, includeDeleted,
    importedFileNames: await importedFileNamesOf({client})})
  const imported = (await client.call('dvr/entry/grid_finished?limit=5000')).entries
    .filter((entry) => /^fetch-import /.test(entry.comment || ''))
  const canReadSettings = await isSettingReadable({shell, name: 'settings.conf'})
  const canReadFavourites = await isSettingReadable({shell, name: 'favourites.txt'})
  const currentSettings = canReadSettings ? await readSettings({shell}) : ''
  return {
    source: sources.source,
    isUnread: Boolean(sources.isUnread || library.isCut || !canReadSettings || !canReadFavourites),
    context,
    library: library.recordings,
    recordings,
    withoutEpisodeId: recordings.filter((recording) => recording.programCrid &&
      !linkOf({recording, context}).uri).length,
    relink: relinkPlan({entries: imported, rows: sources.recordings, context,
      progressKeys: await readProgressKeys({shell})}),
    series: seriesPlan({seriesTags: sources.seriesTags, rules: context.rules, context}),
    favourites: canReadFavourites ? favouritesPlan({sources, context}) : [],
    existingFavourites: canReadFavourites ? await readFavourites({shell}) : [],
    settings: canReadSettings ? settingsPlan({sources, current: currentSettings}) : [],
    currentSettings,
    timezone: timezoneOf(sources.userEnv),
    parental: parentalPlan({localSettings: sources.localSettings,
      status: await readParentalStatus({shell})}),
  }
}

export const NO_CHANNELS = 'no-channels'

const requireChannels = async ({client}) => {
  if (await countChannels({client})) return
  throw withAdvice(Object.assign(new Error(NO_CHANNELS_YET), {code: NO_CHANNELS}), SCAN_FIRST)
}

export const loadImportContext = async ({client, dvb}) => {
  const grid = async (path) => (await client.call(path)).entries || []
  const events = await grid('epg/events/grid?limit=20000')
  const configs = await grid('dvr/config/grid?limit=100')
  return {
    index: channelIndex({channels: await grid('channel/grid?limit=2000'),
      services: await grid('mpegts/service/grid?limit=2000'), dvb}),
    guideTitles: guideTitlesOf(events),
    uriPrefixes: uriPrefixesOf(events),
    dvrConfig: (configs.find((config) => !config.name) || configs[0])?.uuid || null,
    rules: await grid('dvr/autorec/grid?limit=1000'),
  }
}

export const showFetchPlan = ({ui, plan, redact = false}) => {
  const hide = (text) => redact ? '(hidden)' : text
  ui.title('Fetch settings found on this box')
  ui.table([
    ['Read from', {websql: 'Fetch database', dumps: 'Fetch backup files', none: 'nothing found'}[
      plan.source]],
    ['Recordings to move', `${plan.recordings.length} (${gigabytes(plan.recordings)} GB)` +
      `${plan.withoutEpisodeId ? `, ${plan.withoutEpisodeId} without an episode ID until ` +
        'the guide loads' : ''}`],
    ['Imported recordings to fix', relinkSummary(plan.relink)],
    ...(plan.hasSettings === false ? [] : settingsRows(plan)),
  ])
  if (plan.recordings.length) ui.title('Recordings to move into TVHeadend')
  for (const entry of plan.recordings.slice(0, 50)) ui.info(hide(entry.fileName))
  if (plan.relink.length) ui.title('Imported recordings to fix (with --fix-imported)')
  for (const change of plan.relink) {
    ui.info(`${hide(change.recording.title)}: ${changeWords(change)}` +
      `${change.link.channel ? ` (channel ${channelText(change.link.channel)})` : ''}`)
  }
  if (plan.series.length) ui.title('Fetch series recordings')
  for (const entry of plan.series) ui.info(`${hide(entry.name)}: ${seriesWords(entry)}`)
  if (plan.favourites.length) ui.title('Fetch favourite channels')
  for (const entry of plan.favourites) ui.info(favouriteWords(entry))
  ui.line()
}

const settingsRows = (plan) => [
  ['Series recordings', `${countOf(plan.series, 'create')} to add, ` +
    `${countOf(plan.series, 'skip')} skipped`],
  ['Favourite channels', favouritesSummary(plan.favourites)],
  ['Settings', settingsSummary(plan.settings)],
  ['Time zone', plan.timezone || 'not found'],
  ['Parental lock', parentalSummary(plan.parental)],
]

export const applyFetchImport = async ({shell, client, ui, plan, redact = false,
  fixImported = false}) => {
  const nameless = []
  const done = {recordings: 0, nameless, notMoved: 0, relinked: 0, series: 0, favourites: 0, settings: 0, parental: 0}
  if (plan.recordings.length && await ui.confirm(
    `Move ${plan.recordings.length} Fetch recordings into TVHeadend? Files move on the same ` +
    'drive; nothing is copied.', 'import-recordings')) {
    const results = await ui.step('Import old Fetch recordings', () => importRecordings({shell,
      client, plan: plan.recordings, context: plan.context,
      onProgress: ({index, total}) => {
        if (index % 5 === 0) ui.info(`${index + 1} of ${total}`)
      }}))
    const failed = results.filter((r) => !['imported', 'already-imported'].includes(r.outcome))
    for (const entry of failed) {
      ui.warn(`${redact ? entry.record : entry.fileName}: ${entry.outcome}`)
    }
    done.recordings = results.filter((r) => r.outcome === 'imported').length
    done.notMoved = failed.length
    nameless.push(...results.filter((r) => r.isNameless && r.outcome === 'imported').map(({title}) => title))
  }
  if (fixImported && plan.relink.length &&
    await ui.confirm(relinkQuestion(plan.relink), 'fix-imported')) {
    const results = await ui.step('Fix the imported recordings', () =>
      relinkEntries({shell, client, plan: plan.relink}))
    for (const entry of results.filter((r) => !['recreated', 'saved'].includes(r.outcome))) {
      ui.warn(`${redact ? entry.entry.uuid : entry.recording.title}: ${entry.outcome}`)
    }
    done.relinked = results.filter((r) => ['recreated', 'saved'].includes(r.outcome)).length
  }
  const newSeries = plan.series.filter((entry) => entry.action === 'create')
  if (newSeries.length && await ui.confirm(
    `Add ${newSeries.length} series recordings from Fetch (same show, same channel)?`,
    'import-series')) {
    const results = await ui.step('Add the series recordings', () =>
      createSeriesRules({client, plan: plan.series}))
    done.series = results.filter((r) => r.outcome === 'created').length
  }
  done.favourites = await applyFavourites({shell, ui, plan})
  done.settings = await applySettings({shell, ui, plan})
  done.parental = await applyParental({shell, ui, plan})
  return done
}

const applyParental = async ({shell, ui, plan}) => {
  if (plan.parental?.action !== 'import') return 0
  if (!await ui.confirm('Turn on the parental lock with the Fetch PIN and the rating limit ' +
    `${LIMIT_WORDS[plan.parental.limit]}?`, 'import-parental')) return 0
  const outcome = await ui.step('Import the Fetch parental lock',
    () => importParentalLock({shell, plan: plan.parental}))
  const text = parentalOutcomeText({plan: plan.parental, outcome})
  if (outcome === 'imported') ui.info(text)
  else ui.warn(text)
  return outcome === 'imported' ? 1 : 0
}

const applyFavourites = async ({shell, ui, plan}) => {
  const mapped = plan.favourites.filter((entry) => entry.channel)
  if (!mapped.length) return 0
  for (const entry of mapped.filter((item) => item.needsChoice)) {
    const picked = await ui.choose(favouriteQuestion(entry), entry.candidates.map(channelText), 0,
      {key: 'favourite-tie', label: favouriteLabel(entry)})
    entry.channel = entry.candidates[picked]
  }
  const replacing = plan.existingFavourites.length > 0
  const question = replacing
    ? `Replace the ${plan.existingFavourites.length} Freetvbox favourites with ${mapped.length} ` +
      'from Fetch?'
    : `Save ${mapped.length} favourite channels from Fetch?`
  if (!await ui.confirm(question, 'import-favourites')) return 0
  const text = favouritesText(plan.favourites)
  await ui.step(`Save the favourite channels in ${FAVOURITES_FILE}`,
    () => writeFavourites({shell, text}))
  return text.split('\n').filter(Boolean).length
}

const favouriteQuestion = (entry) => {
  const words = fetchFavouriteWords(entry)
  return words
    ? `On Fetch, favourite ${entry.position + 1} ${words}. Which channel is it?`
    : `Which channel is Fetch favourite ${entry.position + 1}?`
}

const favouriteLabel = (entry) => {
  const words = fetchFavouriteWords(entry)
  return `Fetch favourite ${entry.position + 1}${words ? `, which ${words}` : ''}`
}

const applySettings = async ({shell, ui, plan}) => {
  const text = mergedSettings({current: plan.currentSettings, plan: plan.settings})
  if (!text) return 0
  const additions = plan.settings.filter((entry) => entry.action === 'add')
  if (!await isSettingReadable({shell, name: 'settings.conf'})) return 0
  if (!await ui.confirm(`Copy ${additions.map(settingText).join(' and ')} from Fetch ` +
    '(used after the next restart)?', 'import-settings')) return 0
  await ui.step(`Save the settings in ${SETTINGS_FILE}`, () => writeSettings({shell, text}))
  return additions.length
}

const relinkQuestion = (relink) => {
  const recreated = relink.filter((change) => change.action === 'recreate')
  const losing = recreated.filter((change) => change.hasProgress).length
  return `Fix the channel and episode details of ${relink.length} imported recordings? ` +
    `${recreated.length} get a new TVHeadend entry for the same file` +
    `${losing ? `; ${losing} lose their resume point` : ''}.`
}

const relinkSummary = (relink) => {
  if (!relink.length) return 'none'
  const recreated = countOf(relink, 'recreate')
  const losing = relink.filter((change) => change.action === 'recreate' && change.hasProgress)
  return `${relink.length} (${recreated} new entries, ${relink.length - recreated} edits` +
    `${losing.length ? `, ${losing.length} with a resume point` : ''})`
}

const favouritesSummary = (favourites) => {
  if (!favourites.length) return 'none'
  const mapped = favourites.filter((entry) => entry.channel).length
  const choices = favourites.filter((entry) => entry.needsChoice).length
  return `${favourites.length} (${mapped} matched, ${choices} to confirm, ` +
    `${favourites.length - mapped} not found)`
}

const settingsSummary = (settings) => {
  const additions = settings.filter((entry) => entry.action === 'add')
  if (additions.length) return additions.map(settingText).join(', ')
  return settings.length ? 'already set in Freetvbox' : 'none'
}

const settingText = ({key, value}) => key === 'resolution'
  ? `resolution ${RESOLUTION_NAMES[value]}`
  : `subtitles ${value ? 'on' : 'off'}`

const changeWords = (change) => [
  change.channelChanges && 'channel',
  change.uriChanges && 'episode ID',
  change.episodeChanges && 'season and episode',
].filter(Boolean).join(', ')

const seriesWords = (entry) => {
  if (entry.action === 'create') {
    return `add on ${channelText(entry.channel)}, ${entry.conf.start_extra} min early, ` +
      `${entry.conf.stop_extra} min late`
  }
  return entry.reason === 'exists' ? 'already set up' : `no channel for "${entry.fetchChannel}"`
}

const favouriteWords = (entry) => {
  const shows = entry.fetchShows?.length
    ? `the channel that showed ${entry.fetchShows.join(' and ')}`
    : `Fetch channel ${entry.fetchId}`
  const label = `${entry.position + 1}. ${entry.fetchName || shows}`
  if (!entry.channel) return `${label}: not found`
  const how = {service: 'channel number', number: 'channel number', name: 'name',
    guide: `guide match ${entry.score}`}[entry.by]
  const choice = entry.needsChoice
    ? `; also ${entry.candidates.slice(1).map(channelText).join(', ')}`
    : ''
  return `${label}: ${channelText(entry.channel)} (by ${how}${choice})`
}

const channelText = (channel) => `${channel.number} ${channel.name}`

const countOf = (list, action) => list.filter((entry) => entry.action === action).length

const gigabytes = (entries) =>
  (entries.reduce((sum, entry) => sum + (entry.bytes || 0), 0) / 1e9).toFixed(0)
