import {connectToBox} from './install.js'
import {KEPT_DIR, KEPT_FILE, RESTORED_FILE, computerContents, computerCopies} from './kept.js'
import {OWN_LISTS, isThin, keptDate} from './kept-settings.js'
import {readFetchSources} from './fetch-sources.js'
import {readFetchLibrary, importPlan} from './fetch-recordings.js'
import {wantedSettings} from './fetch-settings.js'
import {parentalStatusCommand, FETCH_RATING_LIMITS} from './fetch-parental.js'
import {INSTALL_IMPORT_MARKER} from './fetch-import.js'
import {countWords, hasFetchSettings} from './source-choice.js'
import {DATA_DIR, LEGACY_DATA_DIR} from './box.js'
import {friendlyTime} from './friendly-time.js'

export const readInstallSources = async ({host, mac, connect = connectToBox}) => {
  const shell = await connect({host})
  try {
    return await installSourcesOn({shell, mac})
  } finally {
    shell.close?.()
  }
}

export const installSourcesOn = async ({shell, mac}) => {
  const failed = {isUnread: true}
  const lastInstall = await lastInstallOn({shell, mac}).catch(() => failed)
  const fetch = await fetchSourceOn({shell}).catch(() => failed)
  return {
    lastInstall: lastInstall?.isUnread ? null : lastInstall,
    fetch: fetch?.isUnread ? null : fetch?.source ?? null,
    ...(fetch?.isFetchUnread && {isFetchUnread: true}),
    file: null,
    isUnread: Boolean(lastInstall?.isUnread || fetch?.isUnread),
    ...(await isFirstBringInDone({shell}) && {isSettled: true}),
    hasChannels: await hasChannelsOn({shell}),
  }
}

export const NO_SOURCES = {lastInstall: null, fetch: null, file: null, isUnread: true}

export const fileSource = ({name, backup}) => {
  const savedAt = backup.saved_at * 1000
  return {name, savedAt, savedOn: friendlyTime(new Date(savedAt))}
}

const lastInstallOn = async ({shell, mac}) => {
  const {code, output} = await shell.run(keptCountCommand())
  if (code !== 0) throw new Error('The recordings and settings of the last install weren\'t read.')
  const sets = (await withComputerCopies({mac, sets: parseKeptCounts(output)})).filter(isWaiting)
  if (sets.length) return keptSource(sets)
  const id = (await computerCopies(mac)).sort().at(-1)
  const copy = id && await computerContents({mac, id})
  return copy?.hasSettings ? keptSource([{id, recordings: 0, hasSettings: true, isRest: copy.isRest,
    isOnComputer: true}]) : null
}

const withComputerCopies = ({mac, sets}) => Promise.all(sets.map(async (set) => {
  const copy = set.isDamaged && await computerContents({mac, id: set.id})
  return copy ? {id: set.id, isThin: isThin(copy), isRest: copy.isRest, hasSettings: copy.hasSettings,
    shared: set.shared, recordings: copy.hasRecordings ? set.recordings : 0} : set
}))

const keptSource = (sets) => {
  const [last = sets[0], ...earlier] = setsToOffer(sets)
  return {...installOf(last),
    recordings: sets.reduce((sum, {recordings, shared = 0}) => sum + recordings - shared, 0),
    sets: sets.map(({id, recordings, shared}) => ({id, recordings, ...(shared && {shared}),
      hasSettings: id === last.id && last.hasSettings})),
    ...(earlier.length && {earlier: earlier.map(installOf)})}
}

const setsToOffer = (sets) => {
  const withSettings = sets.filter(({hasSettings}) => hasSettings)
  return [...withSettings.filter(({isThin}) => !isThin), ...withSettings.filter(({isThin}) => isThin)]
}

const installOf = ({id, hasSettings, isRest, isOnComputer = false}) => {
  const [year, month, day, hour, minute] = /^(\d{4})(\d\d)(\d\d)(\d\d)(\d\d)/.exec(id).slice(1)
  return {id, hasSettings, isRest, isOnComputer, savedOn: keptDate({id}),
    savedAt: Date.parse(`${year}-${month}-${day}T${hour}:${minute}:00Z`)}
}

const HOLDS_LISTS = 'holds_lists() { [ -n "$(ls "$1/dvr/autorec" 2>/dev/null)" ] || awk \'' +
  '/^file /{ name = substr($0, 6) } ' +
  `/^[|]./ && name ~ /^(autorec\\/.*|${OWN_LISTS.join('|').replaceAll('.', '[.]')})$/ { found = 1 } ` +
  '/^[|].*"id"/ && name == "streams.json" { found = 1 } END { exit !found }\' "$2" 2>/dev/null; }; '

const SHARED_FILES = `tab=$(printf '\\t'); shared_files() { while IFS="$tab" read -r file bytes target; do ` +
  `case "$file" in *.ts) ;; *) continue ;; esac; [ ! -e "$1/$file" ] || continue; for other in ${KEPT_DIR}/*; do ` +
  '[ "$other" = "$1" ] || [ ! -e "$other/$target" ] || { echo "$file"; break; }; done; done < "$1/moves"; }; '

export const keptCountCommand = () => `${HOLDS_LISTS}${SHARED_FILES}for set in ${KEPT_DIR}/*; do [ -d "$set" ] || continue; ` +
  'if [ -f "$set/moves" ]; then count=$(grep -c ".ts$(printf \'\\t\')" "$set/moves"); ' +
  'else count=$({ find "$set/recordings" -type f -name "*.ts"; find "$set/fetch-relink-hold" -type f | ' +
  'grep -v -e "[.]json$" -e "[.]edl$"; } 2>/dev/null | wc -l); fi; ' +
  `text="$set/${KEPT_FILE}"; ` +
  'left=$(sed -n "s/^left //p; s/^rest 1/rest/p" "$text" 2>/dev/null | tr "\\n" " "); ' +
  '[ -z "$left" ] || grep -q "^file " "$text" || left="$left empty"; ' +
  '[ -n "$left" ] || holds_lists "$set" "$text" || left=thin; ' +
  'if [ -f "$text" ] && [ "$(tail -n 1 "$text")" != end ]; then left=damaged; ' +
  '[ ! -f "$set/entries.done" ] || count=0; ' +
  '[ -z "$(ls "$set/dvr/autorec" 2>/dev/null)" ] || left="damaged series"; fi; ' +
  'echo "kept ${set##*/} $count $left"; ' +
  '[ ! -f "$set/moves" ] || echo "shared ${set##*/} $(shared_files "$set" | wc -l)"; done; ' +
  `echo "restored $(cat ${RESTORED_FILE} 2>/dev/null | tr "\\n" " ")"`

export const parseKeptCounts = (text) => {
  const lines = String(text).split('\n').map((line) => line.trim().split(/\s+/))
  const [, ...restoredIds] = lines.find(([key]) => key === 'restored') ?? []
  const shared = new Map(lines.filter(([key]) => key === 'shared').map(([, id, count]) => [id, Number(count)]))
  return lines.filter(([key, id, count]) => key === 'kept' && /^\d+$/.test(id) && /^\d+$/.test(count))
    .map(([, id, count, ...left]) => {
      const isWhole = !left.length || left.includes('thin')
      if (left.includes('damaged')) {
        return {id, isRest: false, isDamaged: true, recordings: Number(count),
          hasSettings: left.includes('series') && !restoredIds.includes(id)}
      }
      const isRest = left.includes('rest')
      return {id, isRest, recordings: isWhole || left.includes('recordings') ? Number(count) : 0,
        isThin: left.includes('thin'), hasSettings: isWhole && !restoredIds.includes(id) ||
          left.includes('settings') || (isRest && !left.includes('empty'))}
    })
    .map((set) => ({...set, shared: set.recordings && shared.get(set.id) || 0}))
    .filter((set) => set.isDamaged || isWaiting(set))
    .sort((a, b) => b.id.localeCompare(a.id))
}

const hasChannelsOn = async ({shell}) => {
  const {output} = await shell.run(channelsSeenCommand()).catch(() => ({output: ''}))
  return {HAS_CHANNELS: true, NO_CHANNELS: false}[output.trim()] ?? null
}

export const channelsSeenCommand = () => `if [ -n "$(ls -d ${CHANNEL_FOLDERS.join(' ')} 2>/dev/null)" ]; ` +
  'then echo HAS_CHANNELS; else echo NO_CHANNELS; fi'

const CHANNEL_FOLDERS = [DATA_DIR, LEGACY_DATA_DIR]
  .map((folder) => `${folder}/alpine/var/lib/tvheadend/channel/config/*`)

const isFirstBringInDone = async ({shell}) => {
  const {output} = await shell.run(`if [ -e ${INSTALL_IMPORT_MARKER} ] || [ -s ${RESTORED_FILE} ]; ` +
    'then echo SETTLED; fi').catch(() => ({output: ''}))
  return output.includes('SETTLED')
}

const isWaiting = ({recordings, hasSettings}) => recordings || hasSettings

const fetchSourceOn = async ({shell}) => {
  if ((await shell.run(`[ -e ${INSTALL_IMPORT_MARKER} ] && echo DONE`)).output.includes('DONE')) {
    return null
  }
  const sources = await readFetchSources({shell})
  if (sources.source === 'none') return {source: null, isFetchUnread: sources.isUnread}
  const library = await readFetchLibrary({shell, sources})
  const isFetchUnread = sources.isUnread || library.isCut
  const fetchPin = (await shell.run(parentalStatusCommand())).output.includes('FETCH_PIN_FOUND')
  return {isFetchUnread, source: fetchSourceOf({sources, fetchPin,
    recordings: importPlan({recordings: library.recordings}).length})}
}

export const fetchSourceOf = ({sources, recordings, fetchPin}) => {
  const found = {
    recordings,
    series: sources.seriesTags.filter((tag) => tag?.name).length,
    favourites: (sources.localSettings.GEN2_FAVORITE_CHANNELS || []).length,
    hasSettings: Object.keys(wantedSettings(sources)).length > 0,
    hasParentalLock: fetchPin &&
      Boolean(FETCH_RATING_LIMITS[Number(sources.localSettings.STB_RATING)]),
  }
  return Object.values(found).some(Boolean) ? found : null
}

export const laterSources = ({sets, plan}) => {
  const waiting = sets.filter(isWaiting)
  return {file: null, isInstalled: true, isLater: true, isUnread: false,
    lastInstall: waiting.length
      ? keptSource(waiting.map((set) => ({...set, isOnComputer: !set.onBox}))) : null,
    fetch: laterFetch(plan), ...(plan.isUnread && {isFetchUnread: true})}
}

const laterFetch = (plan) => {
  if (plan.source === 'none') return null
  const found = {
    recordings: plan.recordings.length,
    series: plan.series.filter(({action}) => action === 'create').length,
    favourites: plan.favourites.filter(({channel}) => channel).length,
    hasSettings: plan.settings.some(({action}) => action === 'add'),
    hasParentalLock: plan.parental?.action === 'import',
  }
  const own = plan.existingFavourites.length
  const isLeft = found.recordings || found.series || found.hasSettings || found.hasParentalLock ||
    (found.favourites && !own)
  return isLeft ? {...found, ownFavourites: own} : null
}

export const laterSummary = ({lastInstall, fetch}) => {
  const words = [
    lastInstall?.recordings > 0 && countWords(lastInstall.recordings, 'Freetvbox recording'),
    lastInstall?.hasSettings && (lastInstall.earlier
      ? `settings from ${lastInstall.earlier.length + 1} installs` : 'settings from your last install'),
    fetch?.recordings > 0 && countWords(fetch.recordings, 'Fetch recording'),
    fetch && hasFetchSettings({fetch}) && 'your Fetch settings',
  ].filter(Boolean)
  const list = words.length > 1 ? `${words.slice(0, -1).join(', ')} and ${words.at(-1)}` : words[0]
  return `Still on the hard drive: ${list}.`
}
