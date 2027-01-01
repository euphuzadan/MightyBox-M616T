import path from 'node:path'
import {DATA_DIR} from './box.js'
import {endsInTime} from './readable-files.js'
import {matchChannel, uriOf} from './fetch-channels.js'

export const PVR_DIR = '/tmp/sda1/PVR'
export const RECORDINGS_DIR_ON_HOST = `${DATA_DIR}/alpine/recordings`
export const IMPORT_DIR_ON_HOST = `${RECORDINGS_DIR_ON_HOST}/Imported`
export const IMPORT_DIR_IN_TVHEADEND = '/recordings/Imported'
export const ORIGINALS_DIR = '/tmp/sda1/PVR/fetch-originals'
export const RELINK_HOLD_DIR = `${DATA_DIR}/fetch-relink-hold`
export const TVHEADEND_ROOT_ON_HOST = `${DATA_DIR}/alpine`
export const PROGRESS_FILE = `${DATA_DIR}/progress.txt`

const DETAILS_SECONDS = 10
const LIST_SECONDS = 180
const UPTIME = 'now=0; { IFS=. read -r now rest < /proc/uptime; } 2>/dev/null;'

export const readFetchLibrary = async ({shell, sources}) => {
  if (!sources.recordings.length) return {recordings: [], reason: 'no-database'}
  const {output} = await shell.run(libraryCommand(), {timeoutMs: (LIST_SECONDS + 60) * 1000})
  const onDisk = output.split('\n').filter((line) => line.startsWith('record')).map((line) => {
    const [record, diskId, bytes, details] = line.trim().split(/\s+/)
    return {record, diskId, bytes: Number(bytes), isUnread: details === UNREAD}
  })
  const byDiskId = rowsByDiskId(sources.recordings)
  const recordings = onDisk.filter((file) => file.bytes > 0).map((file) => {
    const meta = byDiskId.get(file.diskId)
    return meta ? describe({file, meta}) : {record: file.record, diskId: file.diskId,
      bytes: file.bytes, title: `Fetch recording ${file.record}`, unmatched: true,
      ...(file.isUnread && {isNameless: true})}
  })
  return {recordings: markDuplicates(recordings), isCut: output.split('\n').includes(CUT)}
}

const UNREAD = 'unread'
const CUT = 'more'

const libraryCommand = () => {
  const header = 'dd if="$f" bs=24 count=1'
  const isHeaderRead = endsInTime(`${header} > /dev/null 2>&1`, DETAILS_SECONDS)
  return `cd ${PVR_DIR} 2>/dev/null && { ${UPTIME} began=$now; for f in record*.mda; do ` +
    `[ -f "$f" ] || continue; ${UPTIME} [ $((now - began)) -lt ${LIST_SECONDS} ] || { echo ${CUT}; break; }; ` +
    `n=\${f%.mda}; id=; state=${UNREAD}; if ${isHeaderRead}; then state=read; ` +
    `id=$(${header} 2>/dev/null | tr -cd 0-9); fi; ` +
    `bytes=$([ -f "$n.mpg" ] && ls -l "$n.mpg" | awk '{print $5}'); ` +
    'echo "$n ${id:-0${n#record}} ${bytes:-0} $state"; done; }'
}

export const rowsByDiskId = (rows) => new Map(rows.filter((row) => row.diskId != null)
  .map((row) => [String(row.diskId), row]))

export const importPlan = ({recordings, includeDeleted = false, importedFileNames = []}) => {
  const imported = new Set(importedFileNames.map(episodeKeyOfFile))
  return recordings
    .filter((recording) => includeDeleted || !recording.pendingDelete)
    .filter((recording) => !recording.duplicateOf)
    .map((recording) => ({...recording, fileName: `${fileNameOf(recording)}.ts`}))
    .filter((recording) => !imported.has(episodeKeyOfFile(recording.fileName)))
}

export const importedFileNamesOf = async ({client}) => {
  const entries = (await client.call('dvr/entry/grid_finished?limit=5000')).entries
  return entries.map((entry) => String(entry.filename || '').split('/').pop()).filter(Boolean)
}

export const linkOf = ({recording, context}) => {
  const match = matchChannel(context.index, {lcn: recording.lcn, name: recording.channel})
  const channel = match?.channel || null
  return {
    channel,
    uri: uriOf({crid: recording.programCrid, channel, uriPrefixes: context.uriPrefixes}),
    episodeDisp: episodeDispOf(recording),
  }
}

export const importRecordings = async ({shell, client, plan, context, onProgress = () => {}}) => {
  const existing = await importedDiskIds({client})
  await shell.run(`mkdir -p '${IMPORT_DIR_ON_HOST}' '${ORIGINALS_DIR}'`)
  const results = []
  for (const [index, recording] of plan.entries()) {
    onProgress({index, total: plan.length, recording})
    if (existing.has(recording.diskId)) {
      results.push({...recording, outcome: 'already-imported'})
      continue
    }
    const hostPath = `${IMPORT_DIR_ON_HOST}/${recording.fileName}`
    const moved = await shell.run(`if [ -e ${quote(hostPath)} ]; then echo NAME_TAKEN; ` +
      `elif mv ${PVR_DIR}/${recording.record}.mpg ${quote(hostPath)}; then ` +
      `chmod 664 ${quote(hostPath)}; mv ${PVR_DIR}/${recording.record}.mda ` +
      `${PVR_DIR}/${recording.record}.nav ${ORIGINALS_DIR}/ 2>/dev/null; echo MOVED; ` +
      'else echo MOVE_FAILED; fi')
    if (!moved.output.includes('MOVED')) {
      results.push({...recording, outcome: moved.output.includes('NAME_TAKEN') ? 'name-taken'
        : 'move-failed'})
      continue
    }
    try {
      await client.call('dvr/entry/create', {conf: entryConf({recording,
        link: linkOf({recording, context}),
        filename: `${IMPORT_DIR_IN_TVHEADEND}/${recording.fileName}`})})
      results.push({...recording, outcome: 'imported'})
    } catch (error) {
      await shell.run(moveBackCommand({hostPath, record: recording.record}))
      results.push({...recording, outcome: 'tvheadend-refused', error: error.message})
    }
  }
  return results
}

const moveBackCommand = ({hostPath, record}) =>
  `mv ${quote(hostPath)} ${PVR_DIR}/${record}.mpg; for kind in mda nav; do ` +
  `[ ! -e ${ORIGINALS_DIR}/${record}.$kind ] || ` +
  `mv ${ORIGINALS_DIR}/${record}.$kind ${PVR_DIR}/${record}.$kind; done`

export const entryConf = ({recording, link, filename}) => ({
  enabled: true, start: recording.start, stop: recording.stop,
  ...(link.channel ? {channel: link.channel.uuid} : {}),
  channelname: link.channel?.name || recording.channel,
  title: {eng: recording.title},
  ...(recording.subtitle ? {subtitle: {eng: recording.subtitle}} : {}),
  ...(recording.description ? {description: {eng: recording.description}} : {}),
  ...(link.episodeDisp ? {episode: link.episodeDisp} : {}),
  ...(link.uri ? {uri: link.uri} : {}),
  comment: `fetch-import ${recording.diskId} ${recording.record}`,
  files: [{filename, start: recording.start, stop: recording.stop, size: recording.bytes}],
})

export const relinkPlan = ({entries, rows, context, progressKeys = new Set()}) => {
  const byDiskId = rowsByDiskId(rows)
  return entries.flatMap((entry) => {
    const [, diskId, record] = /^fetch-import (\d+) (\S+)/.exec(entry.comment || '') || []
    const meta = diskId && byDiskId.get(diskId)
    if (!meta) return []
    const recording = describe({file: {record, diskId, bytes: entry.filesize}, meta})
    const link = linkOf({recording, context})
    const channelChanges = Boolean(link.channel && link.channel.uuid !== entry.channel)
    const uriChanges = Boolean(link.uri && link.uri !== entry.uri)
    const episodeChanges = Boolean(link.episodeDisp && link.episodeDisp !== entry.episode_disp)
    if (!channelChanges && !uriChanges && !episodeChanges) return []
    return [{entry, recording, link, action: channelChanges || uriChanges ? 'recreate' : 'save',
      channelChanges, uriChanges, episodeChanges, hasProgress: progressKeys.has(entry.uuid)}]
  })
}

export const relinkEntries = async ({shell, client, plan, onProgress = () => {}}) => {
  await recoverHeldFiles({shell, client})
  const results = []
  for (const [index, change] of plan.entries()) {
    onProgress({index, total: plan.length, change})
    const outcome = change.action === 'save'
      ? await saveEpisode({client, change})
      : await recreateEntry({shell, client, change})
    results.push({...change, outcome})
  }
  return results
}

export const readProgressKeys = async ({shell}) => {
  const {output} = await shell.run(`cat ${PROGRESS_FILE} 2>/dev/null`)
  return new Set(output.split('\n').map((line) => line.split('\t')[0]).filter(Boolean))
}

export const episodeDispOf = ({season, episode}) => {
  if (season && episode) return `Season ${season}.Episode ${episode}`
  if (episode) return `Episode ${episode}`
  return season ? `Season ${season}` : null
}

export const describe = ({file, meta}) => {
  const season = Number(meta.seriesNumber) || null
  const episode = Number(meta.episodeNumber) || null
  return {
    record: file.record,
    diskId: file.diskId,
    bytes: file.bytes,
    title: meta.name || `Fetch recording ${file.record}`,
    subtitle: meta.episodeTitle || null,
    description: meta.description || null,
    season,
    episode,
    channel: meta.channelName || '',
    lcn: Number(meta.channelNumber) || null,
    programCrid: meta.programCRID || null,
    seriesCrid: meta.seriesCRID || null,
    seriesLinkId: meta.seriesLinkId || null,
    start: Math.round((meta.startDate || meta.programStartDate) / 1000),
    stop: Math.round((meta.endDate || meta.programEndDate) / 1000),
    programId: meta.programId || null,
    pendingDelete: Boolean(meta.pendingDelete),
  }
}

const saveEpisode = async ({client, change}) => {
  try {
    await client.call('idnode/save', {node: {uuid: change.entry.uuid,
      episode_disp: change.link.episodeDisp}})
    return 'saved'
  } catch {
    return 'tvheadend-refused'
  }
}

const recreateEntry = async ({shell, client, change}) => {
  const {entry} = change
  const filename = String(entry.filename || '')
  if (!filename.startsWith(`${IMPORT_DIR_IN_TVHEADEND}/`)) return 'not-an-imported-file'
  const hostPath = `${TVHEADEND_ROOT_ON_HOST}${filename}`
  const held = `${RELINK_HOLD_DIR}/${entry.uuid}`
  const conf = recreatedConf({change, filename})
  await shell.run(`mkdir -p ${RELINK_HOLD_DIR}`)
  await shell.upload({data: Buffer.from(JSON.stringify({hostPath, conf})), path: `${held}.json`,
    mode: '600'})
  const hold = await shell.run(`[ -f ${quote(hostPath)} ] && [ ! -e ${held} ] && ` +
    `mv ${quote(hostPath)} ${held} && echo HELD`)
  if (!hold.output.includes('HELD')) {
    await shell.run(`rm -f ${held}.json`)
    return 'file-not-found'
  }
  try {
    await client.call('idnode/delete', {uuid: entry.uuid})
  } catch {
    await putBack({shell, held, hostPath})
    await shell.run(`rm -f ${held}.json`)
    return 'tvheadend-refused'
  }
  if (!await putBack({shell, held, hostPath})) return 'file-left-in-hold'
  const outcome = await createWithFallback({client, conf, channelname: entry.channelname})
  await shell.run(`rm -f ${held}.json`)
  return outcome
}

const createWithFallback = async ({client, conf, channelname}) => {
  try {
    await client.call('dvr/entry/create', {conf})
    return 'recreated'
  } catch {
    const {channel, uri, ...unlinked} = conf
    const saved = await client.call('dvr/entry/create', {conf: {...unlinked, channelname}})
      .then(() => true, () => false)
    return saved ? 'recreated-without-link' : 'entry-lost'
  }
}

export const recoverHeldFiles = async ({shell, client}) => {
  const {output} = await shell.run(`ls ${RELINK_HOLD_DIR}/*.json 2>/dev/null`)
  const sidecars = output.split('\n').map((line) => line.trim()).filter((line) =>
    line.endsWith('.json'))
  let recovered = 0
  for (const sidecar of sidecars) {
    const saved = parseJson((await shell.run(`cat ${sidecar}`)).output)
    const filename = saved?.conf?.files?.[0]?.filename
    if (!saved?.hostPath || !filename) continue
    if (!await putBack({shell, held: sidecar.replace(/\.json$/, ''), hostPath: saved.hostPath})) {
      continue
    }
    const entries = (await client.call('dvr/entry/grid_finished?limit=5000')).entries
    if (!entries.some((entry) => entry.filename === filename)) {
      await createWithFallback({client, conf: saved.conf, channelname: saved.conf.channelname})
      recovered++
    }
    await shell.run(`rm -f ${sidecar}`)
  }
  return recovered
}

const putBack = async ({shell, held, hostPath}) => {
  const {output} = await shell.run(`mkdir -p ${quote(path.posix.dirname(hostPath))}; ` +
    `[ -e ${quote(hostPath)} ] || mv ${held} ${quote(hostPath)}; [ -f ${quote(hostPath)} ] && ` +
    'echo BACK')
  return output.includes('BACK')
}

const parseJson = (text) => {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}

const recreatedConf = ({change: {entry, recording, link}, filename}) => ({
  ...entryConf({recording: {...recording, start: entry.start, stop: entry.stop,
    bytes: entry.filesize}, link, filename}),
  title: {eng: entry.disp_title || recording.title},
  comment: entry.comment,
  playposition: entry.playposition || 0,
  playcount: entry.playcount || 0,
})

const markDuplicates = (recordings) => {
  const seen = new Map()
  const ordered = [...recordings].sort((a, b) => b.bytes - a.bytes)
  for (const recording of ordered) {
    const key = recording.season && recording.episode
      ? `${recording.title}|S${recording.season}E${recording.episode}`
      : recording.programId ? `${recording.title}|program ${recording.programId}` : null
    if (!key) continue
    if (seen.has(key)) recording.duplicateOf = seen.get(key).record
    else seen.set(key, recording)
  }
  return recordings
}

const fileNameOf = (recording) => {
  const date = recording.start ? new Date(recording.start * 1000).toISOString().slice(0, 10) : ''
  const code = recording.season && recording.episode
    ? `S${String(recording.season).padStart(2, '0')}E${String(recording.episode).padStart(2, '0')}`
    : recording.subtitle
  return [recording.title, code, date].filter(Boolean).join(' - ')
    .replace(/[/\\:*?"<>|\u0000-\u001f]/g, '').replace(/\s+/g, ' ').trim().slice(0, 180)
}

const importedDiskIds = async ({client}) => {
  const {entries} = await client.call('dvr/entry/grid_finished?limit=5000')
  return new Set(entries.map((entry) => /^fetch-import (\d+)/.exec(entry.comment || '')?.[1]).filter(Boolean))
}

const episodeKeyOfFile = (fileName) => {
  const parts = fileName.replace(/\.ts$/, '').split(' - ')
  return /^S\d+E\d+$/.test(parts[1] || '') ? `${parts[0]} - ${parts[1]}` : parts.join(' - ')
}

const quote = (text) => `'${text.replace(/'/g, `'\\''`)}'`
