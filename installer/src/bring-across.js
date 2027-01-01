import {forgetUsedUpSets, moveAllFilesBack, noteSettingsCame, restoreKeptSet} from './kept.js'
import {restoreBackupFile} from './backup-file.js'
import {planFetchImport, showFetchPlan, applyFetchImport, installImportDone,
  markInstallImportDone} from './fetch-import.js'
import {recoverHeldFiles} from './fetch-recordings.js'
import {SETTING_FILES, settingsWait, unreadBoxFiles} from './waiting-settings.js'
import {FETCH_SETTING_KEYS} from './source-choice.js'
import {noteSettingsBack} from './unfinished-install.js'

export const bringAcross = async ({shell, client, ui, mac, chosen, isLater = false,
  restoreKept = restoreKeptSet, restoreFile = restoreBackupFile, readPlan = planFetchImport}) => {
  if (!chosen) return null
  await recoverHeldFiles({shell, client}).catch(() => {})
  const {answers, sources, backup} = chosen
  const kept = await bringLastInstall({shell, client, ui, mac, chosen, restoreKept})
  const file = answers.source === 'file'
    ? await restoreFile({shell, client, ui, chosen: backup}) : {brought: false}
  if (file.brought) await noteBack({shell, mac, from: 'file'})
  const isWhole = !file.failed && !kept.lost.recordings && !kept.lost.settings
  const fetch = await bringFromFetch({shell, client, ui, mac, answers, readPlan, isLater, isWhole})
  return {answers, sources, kept, file, fetch,
    ...([kept, file, fetch].some((part) => part?.isUnread) && {isUnread: true}),
    needsRestart: Boolean(kept.needsRestart || file.brought || fetch?.done.settings ||
      await settingsWait({shell}))}
}

const bringLastInstall = async ({shell, client, ui, mac, chosen: {answers, sources}, restoreKept}) => {
  const chosenId = settingsSetOf({answers, sources})
  const areSettingsLeft = Boolean(chosenId) &&
    (await unreadBoxFiles({shell, names: SETTING_FILES})).length > 0
  const settingsId = areSettingsLeft ? undefined : chosenId
  const sets = setsWithSettingsFirst({...sources.lastInstall, settingsId})
    .map((set) => ({...set, wanted: {
      recordings: answers['restore-recordings'] === true && set.recordings > 0,
      settings: set.id === settingsId}}))
    .filter(({wanted}) => wanted.recordings || wanted.settings)
  const withFiles = sets.filter(({wanted}) => wanted.recordings).map(({id}) => id)
  if (withFiles.length > 1) await moveAllFilesBack({shell, mac, ids: withFiles}).catch(() => {})
  const results = []
  for (const {id, recordings, shared = 0, wanted} of sets) {
    const result = await restoreKept({shell, client, ui, mac, id, wanted})
    if (wanted.settings && result.brought) await noteSettingsBack(mac)
    results.push({...result, wanted, waiting: wanted.recordings ? recordings - shared : 0})
  }
  await forgetUsedUpSets({shell, mac}).catch(() => {})
  const kept = together(results)
  return areSettingsLeft ? {...kept, isUnread: true, lost: {...kept.lost, settings: true}} : kept
}

const settingsSetOf = ({answers: {source}, sources: {lastInstall}}) => source === 'last-install'
  ? lastInstall?.sets.find(({hasSettings}) => hasSettings)?.id
  : lastInstall?.earlier?.find(({id}) => source === `earlier-${id}`)?.id

const setsWithSettingsFirst = ({sets = [], settingsId}) =>
  [...sets].sort((a, b) => Number(b.id === settingsId) - Number(a.id === settingsId))

const together = (results) => {
  const done = results.filter(({brought}) => brought)
  const lost = results.filter(({brought}) => !brought)
  const settings = done.find(({wanted}) => wanted.settings)
  const files = done.flatMap(({files: listed = []}) => listed)
  const sumOf = (key) => results.reduce((sum, result) => sum + (result[key] ?? 0), 0)
  const recordings = sumOf('recordings') - (files.length - new Set(files).size)
  const parts = [...new Set(done.flatMap(({missing}) => Object.keys(missing ?? {})))]
  return {
    brought: done.length > 0,
    settings: Boolean(settings),
    recordings,
    favourites: settings?.favourites, rules: settings?.rules, isRest: settings?.isRest ?? false,
    isKept: settings?.isKept ?? false,
    ...(results.some(({isUnread}) => isUnread) && {isUnread: true}),
    needsRestart: done.some(({needsRestart}) => needsRestart),
    missing: Object.fromEntries(parts.map((part) =>
      [part, done.flatMap(({missing}) => missing?.[part] ?? [])])),
    lost: {recordings: lost.some(({wanted}) => wanted.recordings)
      ? Math.max(0, sumOf('waiting') - recordings) : 0,
      settings: lost.some(({wanted}) => wanted.settings)},
  }
}

const noteBack = async ({shell, mac, from}) => {
  await noteSettingsCame({shell, from})
  await noteSettingsBack(mac)
}

const bringFromFetch = async ({shell, client, ui, mac, answers, readPlan, isLater, isWhole}) => {
  const markDone = async () => { if (isWhole) await markInstallImportDone({shell}) }
  const isWanted = ['import-recordings', ...FETCH_SETTING_KEYS]
    .some((key) => isTicked({answers, key}))
  if (!isLater && await installImportDone({shell})) return null
  const plan = isWanted ? await ui.step('Read the Fetch recordings and settings',
    () => readPlan({shell, client})) : {source: 'none'}
  if (plan.source === 'none') {
    if (plan.isUnread) return {isUnread: true, done: {}, plan: {series: [], favourites: []}}
    await markDone()
    return null
  }
  const wanted = tickedParts({plan, answers})
  showFetchPlan({ui, plan: wanted})
  const done = await applyFetchImport({shell, client, ui: agreeing(ui), plan: wanted})
  if (answers.source === 'fetch') await noteBack({shell, mac, from: 'fetch'})
  await markDone()
  if (wanted.recordings.length && plan.withoutEpisodeId) {
    ui.info('Run "freetvbox import-fetch <address> --fix-imported" tomorrow, when the guide has ' +
      'loaded, to add the missing episode IDs.')
  }
  return {done, plan: wanted, isUnread: Boolean(plan.isUnread)}
}

export const tickedParts = ({plan, answers}) => {
  const listOf = (key, list) => isTicked({answers, key}) ? list : []
  return {...plan, hasSettings: answers.source === 'fetch',
    recordings: listOf('import-recordings', plan.recordings),
    series: listOf('import-series', plan.series),
    favourites: listOf('import-favourites', plan.favourites),
    settings: listOf('import-settings', plan.settings),
    parental: isTicked({answers, key: 'import-parental'}) ? plan.parental : null}
}

const isTicked = ({answers, key}) => answers[key] === true &&
  (answers.source === 'fetch' || !FETCH_SETTING_KEYS.includes(key))

const agreeing = (ui) => ({...ui, confirm: async () => true, ask: async () => 'y',
  choose: (question, options, chosen, details) =>
    ui.choose(question, options, chosen, {...details, isSettled: true})})
