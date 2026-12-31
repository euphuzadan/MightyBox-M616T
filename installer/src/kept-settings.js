import {channelKey, preferredOrder} from './fetch-channels.js'
import {friendlyTime} from './friendly-time.js'
import {withAdvice} from './ui.js'

export const KEPT_FORMAT = 'freetvbox-kept-settings'
export const KEPT_VERSION = 1
export const TEXT_FILES = ['settings.conf', 'favourites.txt', 'reminders.txt',
  'stopped-episodes.txt', 'recorded-episodes.txt', 'recording-priority.txt', 'remote-keys.txt',
  'dlna-name', 'progress.txt', 'deleted.txt', 'pinned.txt', 'hidden-channels.txt', 'remote-buttons',
  'streams.json']
export const STREAM_ID = /^stream-[0-9a-f]{16}$/
export const MARKERS = ['dlna-disabled', 'audio-tracks.disabled']
export const ONE_OFFS = 'one-offs'
export const FETCH_IMPORT_COMMENT = /^fetch-import \d+ record\d+$/
export const ENTRY_FIELDS = ['enabled', 'start', 'stop', 'start_extra', 'stop_extra', 'channelname',
  'title', 'subtitle', 'summary', 'description', 'episode', 'episode_disp', 'uri', 'playposition',
  'playcount', 'pri', 'retention', 'removal', 'comment', 'copyright_year', 'age_rating', 'genre',
  'image', 'fanart_image']
export const RULE_DROPPED_FIELDS = ['uuid', 'channel', 'config_name', 'tag']
const PINNED_RECORDING = 'recording:'
export const REMINDER_MATCH_SECONDS = 300

export const parseKeptSettings = (text) => {
  const lines = String(text).replace(/\r\n/g, '\n').split('\n')
  const version = versionOf(lines[0])
  const parsed = {version, kept: null, freetvbox: null, wifiNetwork: null, dropped: [],
    markers: [], files: {}, isRest: false, left: [], unread: [], complete: false}
  let current = null
  for (const line of lines.slice(1)) {
    if (line.startsWith('|') && current !== null) {
      parsed.files[current].push(line.slice(1))
      continue
    }
    current = null
    const [key, value] = splitOnce(line)
    if (key === 'file' && value) {
      current = value
      parsed.files[value] = []
    }
    if (key === 'end') parsed.complete = true
    if (key === 'rest') parsed.isRest = true
    if (key === 'left') parsed.left.push(value)
    if (key === 'unread') parsed.unread.push(value)
    if (key === 'kept') parsed.kept = value
    if (key === 'freetvbox') parsed.freetvbox = value || null
    if (key === 'wifi-network') parsed.wifiNetwork = value
    if (key === 'dropped') parsed.dropped.push(value)
    if (key === 'marker' && MARKERS.includes(value)) parsed.markers.push(value)
  }
  if (!parsed.complete) throw new Error('The kept settings file is incomplete.')
  return {...parsed, files: Object.fromEntries(Object.entries(parsed.files)
    .map(([name, fileLines]) => [name, fileLines.map((line) => `${line}\n`).join('')]))}
}

export const keptContents = (parsed) => {
  const json = (prefix) => Object.entries(parsed.files)
    .filter(([name]) => name.startsWith(prefix))
    .map(([name, text]) => ({uuid: name.slice(prefix.length), conf: parseJson(text)}))
    .filter((item) => item.conf)
  return {
    version: parsed.version,
    kept: parsed.kept,
    isRest: parsed.isRest,
    ...partsLeft(parsed),
    unread: parsed.unread,
    files: parsed.files,
    unreadable: unreadableIn(parsed.files),
    wifiNetwork: parsed.wifiNetwork,
    dropped: parsed.dropped,
    markers: parsed.markers,
    text: Object.fromEntries(TEXT_FILES.filter((name) => parsed.files[name] !== undefined)
      .map((name) => [name, parsed.files[name]])),
    channels: namedChannels({files: parsed.files, configs: json('channel/'),
      entries: json('recording/')}),
    rules: json('autorec/'),
    entries: json('recording/'),
  }
}

const partsLeft = ({isRest, left}) => {
  const isWhole = !isRest && !left.length
  return {isWhole, hasRecordings: isWhole || left.includes('recordings'),
    hasSettings: isWhole || isRest || left.includes('settings')}
}

const unreadableIn = (files) => Object.entries(files)
  .filter(([name, text]) => /^(autorec|recording)\//.test(name) && !parseJson(text))
  .map(([section, text]) => ({section, text}))

const namedChannels = ({files, configs, entries}) => {
  const channels = new Map()
  const add = ({uuid, number, name}) => {
    if (!uuid || !name || channels.get(uuid)?.number) return
    const known = channels.get(uuid)
    channels.set(uuid, {name: known?.name || name, number: Number(number) || 0})
  }
  for (const {uuid, conf} of configs) add({uuid, number: conf.number, name: conf.name})
  for (const file of ['channel-list.txt', 'favourites.txt', 'hidden-channels.txt']) {
    for (const line of linesOf(files[file])) {
      const [uuid, number, name] = line.split('\t')
      add({uuid, number, name})
    }
  }
  for (const line of linesOf(files['reminders.txt'])) {
    const [, , number, , uuid, name] = line.split('\t')
    add({uuid, number, name})
  }
  for (const {conf} of entries) add({uuid: conf.channel, name: conf.channelname})
  return channels
}

export const isThin = ({isRest, rules, unreadable, text}) => !isRest && !rules.length &&
  !unreadable.some(({section}) => section.startsWith('autorec/')) &&
  !OWN_LISTS.some((name) => linesOf(text[name]).length) && !/"id"/.test(text['streams.json'] ?? '')

export const OWN_LISTS = ['favourites.txt', 'reminders.txt', 'hidden-channels.txt']

export const keptSummary = (contents) => ({
  recordings: contents.entries.filter((entry) => restorableFinished(entry.conf)).length,
  rules: contents.rules.length,
  favourites: linesOf(contents.text['favourites.txt']).length,
  reminders: linesOf(contents.text['reminders.txt']).length,
  settings: Object.keys(contents.text).length,
  wifiNetwork: contents.wifiNetwork,
})

export const entriesPlan = ({contents, present, context, now}) => {
  const existing = new Map(context.entries.flatMap((entry) =>
    filenamesOf(entry).map((filename) => [filename, entry.uuid])))
  const placed = (filename) => present.get(filename) || filename
  return contents.entries.map(({uuid, conf}) => {
    const filenames = filenamesOf(conf)
    if (isFetchImport(conf)) return {uuid, action: 'skip', reason: 'fetch-import'}
    if (filenames.length) {
      const found = filenames.filter((filename) => present.has(filename))
        .map((filename) => existing.get(placed(filename))).find(Boolean)
      if (found) return {uuid, action: 'exists', newUuid: found, filenames: filenames.map(placed)}
      if (conf.fileremoved || !filenames.every((filename) => present.has(filename))) {
        return {uuid, action: 'skip', reason: 'file-missing'}
      }
      return {uuid, action: 'create', filenames: filenames.map(placed),
        conf: entryConf({conf, channel: channelFor({contents, context, conf}), placed})}
    }
    if (!(Number(conf.start) > now) || conf.autorec) return {uuid, action: 'skip', reason: 'past'}
    const channel = channelFor({contents, context, conf})
    if (!channel) return {uuid, action: 'skip', reason: 'no-channel'}
    const scheduled = context.entries.find((entry) => Number(entry.start) === Number(conf.start) &&
      (entry.channel === channel.uuid || sameTitle(entry, conf)))
    if (scheduled) return {uuid, action: 'exists', newUuid: scheduled.uuid}
    return {uuid, action: 'create', conf: entryConf({conf, channel})}
  })
}

export const rulesPlan = ({contents, context}) => contents.rules.map(({uuid, conf}) => {
  const channel = conf.channel ? channelFor({contents, context, conf}) : null
  if (conf.channel && !channel) return {uuid, action: 'skip', reason: 'no-channel', name: conf.name}
  const existing = context.rules.find((rule) => sameRule({rule, conf, channel}))
  if (existing) return {uuid, action: 'exists', newUuid: existing.uuid, name: conf.name}
  return {uuid, action: 'create', name: conf.name, conf: ruleConf({conf, channel,
    configUuid: context.dvrConfig})}
})

export const restoredFiles = ({contents, context, current, entryUuids, ruleUuids, now}) => {
  const files = {}
  const text = contents.text
  if (text['settings.conf'] !== undefined) {
    files['settings.conf'] = mergedSettings({current: current['settings.conf'] || '',
      kept: text['settings.conf']})
  }
  const favourites = favouritesText({contents, context})
  if (favourites) files['favourites.txt'] = favourites
  if (text['reminders.txt'] !== undefined) {
    files['reminders.txt'] = remindersText({contents, context, now})
  }
  if (text['recording-priority.txt'] !== undefined) {
    files['recording-priority.txt'] = linesOf(text['recording-priority.txt'])
      .map((line) => line === ONE_OFFS ? line : ruleUuids.get(line))
      .filter(Boolean).map((line) => `${line}\n`).join('')
  }
  if (text['progress.txt'] !== undefined) {
    files['progress.txt'] = mergedByRecording({current: current['progress.txt'] || '',
      kept: text['progress.txt'], entryUuids})
  }
  if (text['deleted.txt'] !== undefined) {
    files['deleted.txt'] = mergedByRecording({current: current['deleted.txt'] || '',
      kept: text['deleted.txt'], entryUuids})
  }
  if (text['pinned.txt'] !== undefined) {
    files['pinned.txt'] = mergedPins({current: current['pinned.txt'] || '',
      kept: text['pinned.txt'], entryUuids})
  }
  if (text['stopped-episodes.txt'] !== undefined) {
    files['stopped-episodes.txt'] = stoppedText({contents, context})
  }
  if (text['recorded-episodes.txt'] !== undefined) {
    files['recorded-episodes.txt'] = mergedEpisodes({current: current['recorded-episodes.txt'] || '',
      kept: text['recorded-episodes.txt']})
  }
  if (text['remote-buttons'] !== undefined) {
    files['remote-buttons'] = buttonsText({contents, context})
  }
  for (const name of ['remote-keys.txt', 'dlna-name', 'hidden-channels.txt', 'streams.json']) {
    if (text[name] !== undefined) files[name] = text[name]
  }
  return files
}

export const isFetchImport = (conf) => FETCH_IMPORT_COMMENT.test(conf.comment || '') &&
  filenamesOf(conf).every((filename) => filename.startsWith('/recordings/Imported/'))

export const filenamesOf = (conf) => (conf.files || [])
  .map((file) => String(file.filename || '').replace(/\\\//g, '/')).filter(Boolean)
  .concat(conf.filename ? [String(conf.filename)] : [])
  .filter((filename, index, all) => all.indexOf(filename) === index)

export const channelFor = ({contents, context, conf}) => {
  const kept = contents.channels.get(conf.channel)
  return (kept && keptChannelMatch(context.index, kept)) ||
    (conf.channelname && keptChannelMatch(context.index, {name: conf.channelname})) || null
}

export const keptChannelMatch = (index, {number, name}) => {
  const wanted = String(name || '').trim().toLowerCase()
  const exact = index.channels.filter((channel) => channel.name.trim().toLowerCase() === wanted)
  if (exact.length) {
    return exact.find((channel) => channel.number === Number(number)) || preferredOrder(exact)[0]
  }
  const network = channelKey(name)
  if (!network) return null
  const sameNetwork = index.channels.filter((channel) => channelKey(channel.name) === network)
  return sameNetwork.find((channel) => channel.number === Number(number)) ||
    (sameNetwork.length === 1 ? sameNetwork[0] : null)
}

export const mergedSettings = ({current, kept}) => {
  const values = new Map()
  for (const text of [current, kept]) {
    for (const line of linesOf(text)) {
      const at = line.indexOf('=')
      if (at > 0) values.set(line.slice(0, at), line.slice(at + 1))
    }
  }
  return [...values].map(([key, value]) => `${key}=${value}\n`).join('')
}

export const keptDate = ({id, kept, timeZone}) => {
  const date = [dateOfHeader(kept), dateOfId(id)].find((found) => found && !isNaN(found))
  return date ? friendlyTime(date, timeZone) : String(id)
}

const dateOfHeader = (kept) => kept
  ? new Date(String(kept).replace(/([+-]\d{2})(\d{2})$/, '$1:$2'))
  : null

const dateOfId = (id) => {
  const match = /^(\d{4})(\d{2})(\d{2})(\d{2})(\d{2})/.exec(String(id))
  return match ? new Date(`${match[1]}-${match[2]}-${match[3]}T${match[4]}:${match[5]}:00Z`) : null
}

const versionOf = (header = '') => {
  const [format, version] = header.trim().split(' ')
  if (format !== KEPT_FORMAT) throw new Error('This is not a Freetvbox kept settings file.')
  const number = Number(version)
  if (!Number.isInteger(number) || number < 0) {
    throw new Error('The kept settings file has no version number.')
  }
  if (number > KEPT_VERSION) {
    throw withAdvice(new Error(`The kept settings file is version ${number}; this installer ` +
      `reads up to version ${KEPT_VERSION}.`), 'Keep the original file. This preview cannot restore a newer format.')
  }
  return number
}

const splitOnce = (line) => {
  const at = line.indexOf(' ')
  return at < 0 ? [line.trim(), ''] : [line.slice(0, at), line.slice(at + 1)]
}

const restorableFinished = (conf) => !isFetchImport(conf) && filenamesOf(conf).length > 0 &&
  !conf.fileremoved

const entryConf = ({conf, channel, placed = (filename) => filename}) => ({
  ...Object.fromEntries(ENTRY_FIELDS.filter((field) => conf[field] !== undefined)
    .map((field) => [field, conf[field]])),
  ...(channel ? {channel: channel.uuid} : {}),
  ...(conf.files?.length ? {files: conf.files.map((file) => ({
    filename: placed(String(file.filename).replace(/\\\//g, '/')),
    start: file.start ?? conf.start, stop: file.stop ?? conf.stop, size: file.size}))} : {}),
})

const ruleConf = ({conf, channel, configUuid}) => ({
  ...Object.fromEntries(Object.entries(conf).filter(([key]) => !RULE_DROPPED_FIELDS.includes(key))),
  ...(channel ? {channel: channel.uuid} : {}),
  ...(configUuid ? {config_name: configUuid} : {}),
})

const sameTitle = (a, b) => JSON.stringify(a.title || a.disp_title) === JSON.stringify(b.title)

const sameRule = ({rule, conf, channel}) =>
  String(rule.name || '').toLowerCase() === String(conf.name || '').toLowerCase() &&
  String(rule.title || '') === String(conf.title || '') &&
  (rule.channel || '') === (channel?.uuid || '')

const favouritesText = ({contents, context}) => {
  const seen = new Set()
  return linesOf(contents.text['favourites.txt']).map((line) => {
    const [uuid, number, name] = line.split('\t')
    if (STREAM_ID.test(uuid)) return {uuid, number: Number(number), name}
    const kept = contents.channels.get(uuid) || {number: Number(number), name}
    return keptChannelMatch(context.index, kept)
  }).filter((channel) => channel && !seen.has(channel.uuid) && seen.add(channel.uuid))
    .map((channel) => `${channel.uuid}\t${channel.number}\t${cleanText(channel.name)}\n`).join('')
}

const buttonsText = ({contents, context}) => linesOf(contents.text['remote-buttons'])
  .map((line) => {
    const [, button, uuid] = /^(.+)=channel (\S+)$/.exec(line) || []
    if (!button || STREAM_ID.test(uuid)) return line
    const kept = contents.channels.get(uuid)
    const match = kept && keptChannelMatch(context.index, kept)
    if (match) return `${button}=channel ${match.uuid}`
    const isLearnt = button.includes(' ')
    return isLearnt && `${button}=nothing`
  })
  .filter(Boolean).map((line) => `${line}\n`).join('')

const remindersText = ({contents, context, now}) => linesOf(contents.text['reminders.txt'])
  .map((line) => line.split('\t'))
  .filter((fields) => fields.length === 7 && Number(fields[0]) > now)
  .map(([start, stop, number, , channelUuid, channelName, title]) => {
    const kept = contents.channels.get(channelUuid) || {number: Number(number), name: channelName}
    const channel = keptChannelMatch(context.index, kept)
    if (!channel) return null
    const event = context.events.find((candidate) => candidate.channelUuid === channel.uuid &&
      Math.abs(Number(candidate.start) - Number(start)) <= REMINDER_MATCH_SECONDS)
    return [start, stop, channel.number, event?.eventId || 0, channel.uuid,
      cleanText(channel.name), title].join('\t')
  })
  .filter(Boolean).map((line) => `${line}\n`).join('')

const stoppedText = ({contents, context}) => linesOf(contents.text['stopped-episodes.txt'])
  .map((line) => line.split(' '))
  .filter((fields) => fields.length >= 3)
  .map(([uuid, channelUuid, ...rest]) => {
    const kept = contents.channels.get(channelUuid)
    const channel = kept && keptChannelMatch(context.index, kept)
    return channel ? `${[uuid, channel.uuid, ...rest].join(' ')}\n` : ''
  }).join('')

const mergedEpisodes = ({current, kept}) => {
  const lines = new Map([...linesOf(current), ...linesOf(kept)]
    .filter((line) => /^\d+ \S/.test(line))
    .map((line) => [line.slice(line.indexOf(' ') + 1), line]))
  return [...lines.values()].sort((a, b) => parseInt(a, 10) - parseInt(b, 10))
    .map((line) => `${line}\n`).join('')
}

const mergedByRecording = ({current, kept, entryUuids}) => {
  const lines = new Map(linesOf(current).map((line) => [line.split('\t')[0], line]))
  for (const line of linesOf(kept)) {
    const [key, ...rest] = line.split('\t')
    const newKey = entryUuids.get(key)
    if (newKey && !lines.has(newKey)) lines.set(newKey, [newKey, ...rest].join('\t'))
  }
  return [...lines.values()].map((line) => `${line}\n`).join('')
}

const mergedPins = ({current, kept, entryUuids}) => {
  const pins = linesOf(kept).map((line) => {
    if (!line.startsWith(PINNED_RECORDING)) return line
    const newUuid = entryUuids.get(line.slice(PINNED_RECORDING.length))
    return newUuid && `${PINNED_RECORDING}${newUuid}`
  }).filter(Boolean)
  return [...new Set([...pins, ...linesOf(current)])].map((line) => `${line}\n`).join('')
}

export const linesOf = (text) => String(text || '').split('\n').filter((line) => line.trim())

const cleanText = (text) => String(text).replace(/[\t\r\n]+/g, ' ').trim()

const parseJson = (text) => {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}
