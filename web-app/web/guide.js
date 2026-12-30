import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {$, api, askToConfirm, scrollPageTo, sentence, toast} from './dom.js'
import {filterNote, listedChannels} from './radio-list.js'
import {favouriteIds} from './favourites.js'
import {cancelBooking, sendForProgramme} from './moved-programmes.js'
import {PLAY_LABELS, playOnTv} from './on-tv.js'
import {readKeepDeleted} from './stores/recordings.js'
import {refreshScheduled} from './stores/scheduled.js'
import {CHANNEL_CHOICES, FINISH_LATE_CHOICES, KEEP_CHOICES, KEEP_DEFAULT, START_EARLY_CHOICES,
  channelsText, choicesWith, dateText, dayStart, durationText, guideDayText, keepText,
  minutesText, spanText, timeText, weekdayText} from './format.js'

const WIDE_SCREEN = '(min-width: 720px)'
const PIXELS_PER_MINUTE = 4
const GUIDE_DAYS = 7
const HALF_HOUR = 30 * 60
const HOUR = 60 * 60
const WINDOW_LIMIT = 26 * HOUR - 60
const TONIGHT_HOUR = 19
const MARK_FOLLOW_UP_MS = 5000
const SEARCH_WAIT_MS = 250
const SEARCH_KEEP_MS = 60 * 1000
const CHANGED_ON_THE_BOX = [404, 409]
const PENDING = {'record': 'Scheduling…', 'record-series': 'Setting up…',
  'cancel': 'Cancelling…', 'stop': 'Stopping…', 'cancel-series': 'Cancelling…'}

const DEFAULT_PADDING = {start_early: 2, finish_late: 10}
export const CHANNEL_GROUPS = {hd: 'HD channels', sd: 'SD channels'}
export const WATCH_TITLE_LIMIT = 60
const PLACEHOLDER_CHANNELS = 8
const PLACEHOLDER_LENGTHS = [HALF_HOUR, 2 * HALF_HOUR, HALF_HOUR, 3 * HALF_HOUR, 2 * HALF_HOUR]

const state = reactive({day: 0, moment: 'now', channel: '', guide: null, clock: 12,
  centredChannel: '', kind: 'tv', favourites: [], loading: false, kept: {}, scrollTo: true,
  padding: {...DEFAULT_PADDING}, defaults: {...DEFAULT_PADDING, keep: 0},
  typed: '', search: '', found: null, searchTimer: 0, searches: new Map()})

export const wireGuide = () => {
  $('programme-close').addEventListener('click', () => $('programme').close())
  $('series-options-close').addEventListener('click', () => $('series-options').close())
}

export const loadGuide = async ({showPlaceholder = false} = {}) => {
  switchKind($('view-guide').dataset.kind === 'radio' ? 'radio' : 'tv')
  const {day} = state
  const span = guideWindow(day)
  const loading = api('GET', `guide?from=${span.from}&to=${span.to}`)
  const favourites = favouriteIds().catch(() => state.favourites)
  if ((showPlaceholder || !state.guide) && !(state.search && state.found)) {
    showGuidePlaceholder(span)
  }
  try {
    const guide = await loading
    const favouritesNow = await favourites
    if (state.day !== day) return
    Object.assign(state, {guide, clock: guide.clock, loading: false, favourites: favouritesNow})
    state.kept[state.kind] = {day, guide}
  } catch (error) {
    if (state.day !== day) return
    if (state.loading) Object.assign(state, {guide: null, loading: false})
    throw error
  }
}

export const guideState = state

export const chooseDay = async (day, moment) => {
  Object.assign(state, {day, moment, scrollTo: true})
  try {
    await loadGuide({showPlaceholder: true})
  } catch (error) {
    toast(error.message)
  }
}

export const pickChannel = (uuid) => { state.channel = uuid }

export const openChannel = (uuid) => {
  state.channel = uuid
  scrollPageTo(0)
}

export const typeSearch = (text) => {
  state.typed = text
  clearTimeout(state.searchTimer)
  state.searchTimer = setTimeout(searchGuide, SEARCH_WAIT_MS)
}

export const refreshFavourites = async () => {
  state.favourites = await favouriteIds()
}

export const shownChannels = (guide) => listedChannels({guide, favourites: state.favourites,
  kind: state.kind})

export const guideSummary = ({wide}) => {
  const dayMoment = dayStart(new Date(), state.day).getTime() / 1000
  return [dateText(dayMoment, wide),
    filterNote({guide: state.guide, favourites: state.favourites, kind: state.kind})]
    .filter(Boolean).join(' · ')
}

export const guideDays = () => [
  ...Array.from({length: GUIDE_DAYS}, (_, day) => ({key: `day-${day}`, day, moment: null,
    label: day === 0 ? 'Today' : weekdayText(dayStart(new Date(), day).getTime() / 1000),
    pressed: day === state.day})),
  {key: 'now', day: 0, moment: 'now', label: 'Now',
    pressed: state.day === 0 && state.moment === 'now'},
  {key: 'tonight', day: 0, moment: 'tonight', label: 'Tonight',
    pressed: state.day === 0 && state.moment === 'tonight'},
]

export const eventsOf = (channel) =>
  state.guide.events.filter((event) => event.channel === channel.uuid)

export const focusMoment = () => (state.day === 0 && state.moment !== 'tonight'
  ? state.guide.now
  : tonight())

export const timingClass = (event, now) => [
  event.stop <= now && 'aired',
  event.start <= now && now < event.stop && 'on-now',
  event.mark].filter(Boolean).join(' ')

export const NO_INFORMATION = 'No programme information'
export const GRID_PIXELS_PER_MINUTE = PIXELS_PER_MINUTE
export const GUIDE_WIDE_SCREEN = WIDE_SCREEN

const switchKind = (kind) => {
  if (state.kind === kind) return
  Object.assign(state, {kind, channel: '', centredChannel: '', guide: keptGuide(kind),
    scrollTo: true})
}

const keptGuide = (kind) => {
  const kept = state.kept[kind]
  return kept?.day === state.day ? kept.guide : null
}

const showGuidePlaceholder = ({from, to}) => {
  Object.assign(state, {guide: placeholderGuide({from, to}), scrollTo: true, loading: true})
}

const placeholderGuide = ({from, to}) => {
  const channels = Array.from({length: PLACEHOLDER_CHANNELS}, (_, index) => ({
    uuid: `placeholder-${index}`, number: 10 + index, name: 'Channel name', definition: 'unknown',
    radio: state.kind === 'radio'}))
  const now = Math.floor(Date.now() / 1000)
  const events = channels.flatMap((channel, index) => placeholderEvents(channel, index, {from, to}))
  return {from, to, now, channels, events, channel_filter: 'all', clock: state.clock}
}

const placeholderEvents = (channel, index, {from, to}) => {
  const events = []
  for (let start = from, step = index; start < to; step += 1) {
    const stop = Math.min(start + PLACEHOLDER_LENGTHS[step % PLACEHOLDER_LENGTHS.length], to)
    events.push({channel: channel.uuid, start, stop, title: 'Programme title',
      subtitle: 'Episode name'})
    start = stop
  }
  return events
}

export const loadScheduled = async () => {
  const {clock, defaults} = await refreshScheduled()
  state.clock = clock
  if (defaults) state.defaults = defaults
}

const guideWindow = (day) => {
  const now = Math.floor(Date.now() / 1000)
  if (day === 0) {
    const from = Math.floor(now / HALF_HOUR) * HALF_HOUR - HALF_HOUR
    const midnight = dayStart(new Date(), 1).getTime() / 1000
    return {from, to: Math.min(midnight + 2 * HOUR, from + WINDOW_LIMIT)}
  }
  const from = dayStart(new Date(), day).getTime() / 1000
  return {from, to: dayStart(new Date(), day + 1).getTime() / 1000}
}

const searchGuide = async () => {
  const query = state.typed.trim()
  state.search = query
  if (!query) {
    state.found = null
    return
  }
  const kept = state.searches.get(query)
  if (kept && Date.now() - kept.at < SEARCH_KEEP_MS) {
    state.found = kept.found
    return
  }
  try {
    const found = await api('GET', `guide/search?q=${encodeURIComponent(query)}`)
    state.searches.set(query, {found, at: Date.now()})
    if (state.search !== query) return
    state.found = found
  } catch (error) {
    toast(error.message)
  }
}

const tonight = () => {
  const date = dayStart(new Date(), state.day)
  date.setHours(TONIGHT_HOUR)
  return date.getTime() / 1000
}

export const markText = (event) => {
  if (event.mark === 'recording') return 'Recording now'
  if (event.series) return 'Series recording scheduled'
  return event.mark ? 'One-off recording scheduled' : ''
}

export const programmeSheet = reactive({event: null, mode: 'info', path: '', label: '',
  pending: ''})

export const optionsSheet = reactive({kind: '', recording: null, rule: null, values: {},
  preview: null, added: null, saving: false})

export const openProgramme = async (event) => {
  state.padding = {...DEFAULT_PADDING, ...state.guide?.padding}
  Object.assign(programmeSheet, {event, mode: 'info', pending: ''})
  $('programme').showModal()
  try {
    const details = await sendForProgramme({method: 'GET', event})
    if (programmeSheet.event?.id !== event.id) return
    programmeSheet.event = {...details, one_off: event.one_off}
  } catch (error) {
    toast(error.message)
  }
}

export const sheetChannelName = (event) => event.channel_name ||
  state.guide?.channels.find((candidate) => candidate.uuid === event.channel)?.name || ''

export const sheetAiring = (event) => [sheetChannelName(event),
  `${guideDayText(event.start)} ${spanText(event.start, event.stop, state.clock)}`,
  durationText(event.stop - event.start)].filter(Boolean).join(' · ')

export const sheetActions = (event) => {
  if (event.stop <= Math.floor(Date.now() / 1000)) return []
  if (!event.mark) {
    const started = event.start <= Math.floor(Date.now() / 1000)
    return [{label: 'Record', path: 'record', style: started ? 'quiet' : 'primary', extra: true},
      !event.one_off &&
        {label: 'Record series', path: 'record-series', style: 'quiet', extra: true}]
      .filter(Boolean)
  }
  const first = event.mark === 'recording'
    ? {label: 'End recording', path: 'cancel', kind: 'stop', confirm: STOP_CONFIRM}
    : event.series
      ? {label: 'Skip this episode', path: 'cancel', kind: 'skip'}
      : {label: 'Cancel recording', path: 'cancel'}
  return [first, event.series &&
    {label: 'Cancel series', path: 'cancel-series', confirm: SERIES_CONFIRM}]
    .filter(Boolean).map((action) => ({style: 'quiet', kind: action.path, ...action}))
}

export const chooseSheetAction = (event, action) => {
  if (action.extra) return Object.assign(programmeSheet, {mode: 'extra', path: action.path,
    label: action.label})
  if (action.confirm) return confirmProgrammeAction(event, action, action.confirm)
  runProgrammeAction(event, action)
}

export const showSheetInfo = () => { programmeSheet.mode = 'info' }

export const playFromSheet = async (event) => {
  programmeSheet.pending = 'play'
  if (await playOnTv({channel: event.channel, name: sheetChannelName(event)})) {
    $('programme').close()
  }
  programmeSheet.pending = ''
}

export const playLabel = () => PLAY_LABELS[state.kind]

export const guidePadding = () => state.padding

export const pendingText = ({kind, path}) => PENDING[kind] || PENDING[path]

const STOP_CONFIRM = {title: 'End recording?', note: 'The part already recorded is kept.',
  action: 'End recording', keep: 'Keep recording'}

const SERIES_CONFIRM = {title: 'Cancel this series?',
  note: 'No more episodes are recorded. Recorded ones are kept.',
  action: 'Cancel series', keep: 'Keep series'}

export const DONE = {
  'record': (title) => `Scheduled “${title}”.`,
  'record-series': (title) => `Series recording set for “${title}”.`,
  'cancel': (title) => `Cancelled “${title}”.`,
  'skip': (title) => `Skipped “${title}”.`,
  'stop': (title) => `Stopped “${title}”. The part already recorded is kept.`,
  'cancel-series': (title) => `Cancelled the series recording of “${title}”.`,
  'pause-series': (title) => `Paused the series recording of “${title}”.`,
  'resume-series': (title) => `Resumed the series recording of “${title}”.`,
}

const confirmProgrammeAction = (event, action, {title, note, action: label, keep}) => {
  $('programme').close()
  askToConfirm({title, body: `${event.title}. ${note}`, action: label, keep,
    onConfirm: () => runProgrammeAction(event, action)})
}

const runProgrammeAction = async (event, {path, kind = path}) => {
  programmeSheet.pending = kind
  const padded = path === 'record' || path === 'record-series'
  try {
    await sendForProgramme({method: 'POST', event, path,
      body: padded ? {...state.padding} : undefined})
    $('programme').close()
    toast(DONE[kind](event.title))
    await refreshAfterChange()
  } catch (error) {
    toast(error.message)
    refreshAfterRefusal(error)
    Object.assign(programmeSheet, {mode: 'info'})
  } finally {
    programmeSheet.pending = ''
  }
}

export const runExtraTimeAction = () => runProgrammeAction(programmeSheet.event,
  {path: programmeSheet.path})

export const refreshAfterChange = async () => {
  const refresh = () => {
    state.searches.clear()
    if (document.body.dataset.view === 'scheduled') return loadScheduled()
    return Promise.all([loadGuide(), state.found && searchGuide()])
  }
  await refresh()
  setTimeout(() => refresh().catch(() => {}), MARK_FOLLOW_UP_MS)
}

export const refreshAfterRefusal = ({status}) => {
  if (CHANGED_ON_THE_BOX.includes(status)) refreshAfterChange().catch(() => {})
}

export const openScheduledExtraTime = (recording) => {
  Object.assign(optionsSheet, {kind: 'extra', recording, rule: null, saving: false,
    values: {start_early: recording.start_early, finish_late: recording.finish_late}})
  $('series-options').showModal()
}

export const confirmScheduledCancel = (recording) => askToConfirm(recording.series
  ? {
    title: 'Skip this episode?',
    body: `${recording.title}, ${guideDayText(recording.start)} ` +
      `${timeText(recording.start, state.clock)}. The rest of the series is still recorded.`,
    action: 'Skip episode',
    keep: 'Keep episode',
    onConfirm: () => cancelScheduled(recording, 'skip'),
  }
  : {
    title: 'Cancel this recording?',
    body: `${recording.title}, ${guideDayText(recording.start)} ` +
      `${timeText(recording.start, state.clock)}.`,
    action: 'Cancel recording',
    keep: 'Keep recording',
    onConfirm: () => cancelScheduled(recording, 'cancel'),
  })

const cancelScheduled = async (recording, kind) => {
  try {
    await cancelBooking(recording)
  } catch (error) {
    refreshAfterRefusal(error)
    throw error
  }
  toast(DONE[kind](recording.title))
  await refreshAfterChange()
}

export const ruleChannel = (rule) =>
  (rule.watch && CHANNEL_GROUPS[rule.channels]) || rule.channel

export const openSeriesOptions = (rule) => {
  readKeepDeleted().catch(() => {})
  Object.assign(optionsSheet, {kind: 'series', rule, recording: null, saving: false,
    values: {start_early: rule.start_early, finish_late: rule.finish_late, keep: rule.keep,
      skip_recorded: rule.skip_recorded !== false,
      ...(rule.watch && {channels: rule.channels || 'both'})}})
  $('series-options').showModal()
}

export const openWatchWords = async (words, added) => {
  const preview = await api('GET', `watchlist/preview?words=${encodeURIComponent(words)}`)
  Object.assign(optionsSheet, {kind: 'words', rule: null, recording: null, saving: false,
    preview, added, values: {descriptions: false}})
  $('series-options').showModal()
}

export const WATCH_MATCH_LIMIT = 100
export const TOO_MANY_MATCHES = 'Too many programmes match. Try a longer name.'

export const tooManyMatches = ({titles, descriptions}, everywhere) =>
  (everywhere ? descriptions : titles) > WATCH_MATCH_LIMIT

export const watchWordsChoices = ({titles, descriptions}) => [
  [false, `Titles · ${comingUpText(titles)}`],
  [true, `Titles and descriptions · ${comingUpText(descriptions)}`]]

export const watchWordsProgrammes = ({programmes}, descriptions) =>
  programmes.filter((programme) => descriptions || programme.in_title)

export const addWatchWords = async () => {
  const {preview, values} = optionsSheet
  optionsSheet.saving = true
  try {
    const {result} = await api('POST', 'watchlist',
      {words: preview.words, descriptions: values.descriptions})
    $('series-options').close()
    optionsSheet.added()
    toast(sentence(result))
    await refreshAfterChange()
  } catch (error) {
    toast(error.message)
  } finally {
    optionsSheet.saving = false
  }
}

export const watchWordsTime = ({start, stop}) =>
  `${guideDayText(start, new Date(), true)} · ${spanText(start, stop, state.clock)}`

const comingUpText = (count) => (count ? `${count} coming up` : 'Not in the Guide yet')

export const saveOptions = async () => {
  const {kind, recording, rule, values} = optionsSheet
  const title = kind === 'series' ? rule.title || 'Series recording' : recording.title
  optionsSheet.saving = true
  try {
    await api('POST', kind === 'series' ? `series/${rule.uuid}` : `scheduled/${recording.uuid}`,
      {...values})
    $('series-options').close()
    toast(kind === 'series'
      ? `Saved the options for “${title}”.`
      : `Saved the extra time for “${title}”.`)
    await refreshAfterChange()
  } catch (error) {
    toast(error.message)
    refreshAfterRefusal(error)
  } finally {
    optionsSheet.saving = false
  }
}

export const keepChoices = (keep) => [KEEP_DEFAULT, ...choicesWith(KEEP_CHOICES, keep)]
  .map((choice) => [choice, choice === KEEP_DEFAULT
    ? `Default: ${keepText(state.defaults.keep)}`
    : keepText(choice)])

export const paddingChoices = (name, value) =>
  choicesWith(name === 'start_early' ? START_EARLY_CHOICES : FINISH_LATE_CHOICES, value)
    .map((minutes) => [minutes, minutesText(minutes)])

export const skipRecordedChoices = () => [[true, 'On'], [false, 'Off']]

export const channelChoices = () => CHANNEL_CHOICES.map((channels) =>
  [channels, channelsText(channels)])
