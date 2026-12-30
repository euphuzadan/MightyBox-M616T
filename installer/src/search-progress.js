import {muxFrequency} from './weak-channels.js'

export const showProgress = ({ui, event}) => {
  const text = progressText(event)
  if (ui.progress) ui.progress({...event, text})
  else ui.info(text)
}

export const channelNames = ({services, muxes, weakFrequencies = []}) => {
  const shown = new Set(muxes.filter((mux) => !weakFrequencies.includes(muxFrequency(mux)))
    .map(({uuid}) => uuid))
  const named = services.filter((service) => shown.has(service.multiplex_uuid) &&
    service.svcname && service.enabled !== false && !service.encrypted)
  return [...new Set(named.map(({svcname}) => svcname.trim()).filter(Boolean))]
}

const progressText = ({kind, ...event}) => kind === 'signal-search'
  ? searchText(event)
  : channelsText(event)

const searchText = ({stage, frequencies, checked, total, found}) =>
  `${SEARCH_WORDS[stage]} ${joinWords(frequencies.map(megahertz))} MHz ` +
  `(${checked} of ${total} done). Signal on ${found} so far.`

const channelsText = ({done, total, channels, added}) => {
  const read = `${done} of ${total} frequencies read, ${countOf(channels.length)} so far.`
  return added.length ? `${read} New: ${shortList(added)}.` : read
}

const SEARCH_WORDS = {
  first: 'Checking',
  again: 'Checking again on another tuner:',
  beside: 'Checking close by:',
  alone: 'Checking once more:',
}

const LISTED_NAMES = 6

const shortList = (names) => names.length > LISTED_NAMES
  ? `${names.slice(0, LISTED_NAMES).join(', ')} and ${names.length - LISTED_NAMES} more`
  : joinWords(names)

const countOf = (count) => `${count} channel${count === 1 ? '' : 's'}`

const megahertz = (frequency) => String(frequency / 1e6)

const joinWords = (words) => words.length < 2
  ? words.join('')
  : `${words.slice(0, -1).join(', ')} and ${words.at(-1)}`
