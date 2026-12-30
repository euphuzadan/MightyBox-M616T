import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, askToConfirm, toast} from './dom.js'
import {countText, dayText, timeText} from './format.js'
import {parental, settingsPin} from './parental.js'
import {waitText} from './pin-ask.js'
import {nameFromAddress, plainAddress, playlistOf} from './playlist.js'
import {setSettingsSummary} from './settings.js'

export const STREAMS_PAGE = '#settings/streams'
const CHECK_MS = 90000
const CHECKS_AT_ONCE = 2
const BATCH_CHARACTERS = 3000
const LOGO_WIDTH = 256
const LOGO_HEIGHT = 144
const LIST_FULL = 'The list is full. Delete a stream first.'
const BUSY = 429
const NEEDS_PIN = 403
const PIN_WAIT_SECONDS = 60
const BUSY_WAIT_MS = 2000
const PLAIN_WORDS = new Set(['fm', 'am', 'radio', 'tv', 'community', 'live', 'the', 'online',
  'digital', 'channel', 'station'])
const TONES = ['', 'blue', 'orange', 'yellow']
const NOT_ADDABLE = new Set(['address_refused', 'address_too_long'])
const NOT_CHECKED = 'Not checked'

export const streamsStore = reactive({list: [], loaded: false, limit: 100, problem: ''})
export const addStore = reactive({address: '', checking: false, result: null, problem: '',
  name: '', logo: '', busy: false})
export const playlistStore = reactive({title: '', items: [], total: 0, run: 0, busy: false})

export const refreshStreams = async () => {
  try {
    showList(await api('GET', 'streams'))
  } catch (error) {
    if (error.status === 401) throw error
    streamsStore.problem = error.message
  }
}

export const kindOf = ({radio}) => radio ? 'radio' : 'tv'

export const streamsOf = (list, kind) => list.filter((stream) => kindOf(stream) === kind)

export const summaryOf = (list) => {
  const radio = streamsOf(list, 'radio').length
  const tv = list.length - radio
  return [radio && `${radio} radio`, tv && `${tv} TV`].filter(Boolean).join(', ') || 'None'
}

export const stateText = ({state, checked_at: checked, silent_since: since}, clock,
  now = new Date()) => {
  if (state === 'plays') return checked ? 'Plays' : ''
  if (state !== 'silent') return ''
  const day = dayText(since, now)
  return `Not playing since ${day === 'Today' ? '' : `${day} `}${timeText(since, clock)}`
}

export const lastCheckText = ({state, checked_at: checked, reason_short: reason}, clock) => {
  if (!checked) return 'Not checked yet'
  const result = state === 'plays' ? 'Plays' : reason
  return `${result} · ${timeText(checked, clock)}`
}

export const initialsOf = (name) => {
  const words = name.split(/[^\p{L}\p{N}]+/u).filter(Boolean)
  const telling = words.filter((word) => !PLAIN_WORDS.has(word.toLowerCase()))
  const chosen = telling.length ? telling : words
  return chosen.slice(0, 2).map((word) => [...word][0].toUpperCase()).join('') || '?'
}

export const toneOf = (id = '') => TONES[parseInt(id.slice(-4), 16) % TONES.length] ?? ''

export const logoAddress = ({id, logo}) => logo
  ? `/api/v1/streams/logo?id=${encodeURIComponent(id)}&v=${logo}`
  : ''

export const resetAdd = () => Object.assign(addStore, {address: '', checking: false, result: null,
  problem: '', name: '', logo: '', busy: false})

export const editAddress = (address) => Object.assign(addStore, {address, result: null,
  problem: ''})

export const checkAddress = async () => {
  const address = addStore.address.trim()
  if (!address || addStore.checking) return
  Object.assign(addStore, {address, checking: true, result: null, problem: ''})
  try {
    const result = await checkOne(address)
    if (addStore.address !== address) return
    if (result.playlist && openPlaylist({title: nameFromAddress(address), text: result.playlist})) {
      return resetAdd()
    }
    Object.assign(addStore, {result, name: result.station || nameFromAddress(address)})
  } catch (error) {
    addStore.problem = error.message
  } finally {
    addStore.checking = false
  }
}

export const addChecked = async () => {
  if (addStore.busy) return
  addStore.busy = true
  const {address, name, result, logo} = addStore
  try {
    const reply = await api('POST', 'streams/add', {streams: [{name, address,
      radio: result.kind === 'radio', plays: true}]})
    showList(reply)
    if (logo) showList(await api('POST', 'streams/logo', {id: reply.added[0], picture: logo}))
    toast(`${name.trim()} added`)
    resetAdd()
    location.hash = STREAMS_PAGE
  } catch (error) {
    toast(error.message)
  } finally {
    addStore.busy = false
  }
}

export const tryOnTv = async ({name, address, radio}) => {
  try {
    await api('POST', 'streams/try', {name, address, radio})
    toast(`${name} is playing on the TV`)
  } catch (error) {
    toast(error.message)
  }
}

export const openPlaylist = ({title, text}) => {
  const {streams, total} = playlistOf(text)
  if (!streams.length) return false
  const run = playlistStore.run + 1
  const known = new Set(streamsStore.list.map(({address}) => plainAddress(address)))
  Object.assign(playlistStore, {title, total, run, busy: false,
    items: streams.map((stream) => ({...stream, chosen: false, refusal: '', reason: '',
      state: known.has(plainAddress(stream.address)) ? 'known' : 'checking'}))})
  location.hash = `${STREAMS_PAGE}/playlist`
  checkPlaylist(run)
  return true
}

export const stopPlaylist = () => {
  playlistStore.run += 1
  playlistStore.items = []
}

export const canAdd = ({state, refusal}) => state !== 'known' && !NOT_ADDABLE.has(refusal)

export const itemText = ({state, reason, radio}) => {
  if (state === 'checking') return 'Checking'
  const kind = radio ? 'Radio' : 'TV'
  if (state === 'known') return `${kind} · Already added`
  return `${kind} · ${state === 'plays' ? 'Plays' : reason}`
}

export const addChosen = async () => {
  if (playlistStore.busy) return
  playlistStore.busy = true
  const chosen = playlistStore.items.filter((item) => item.chosen && canAdd(item))
  let added = 0
  let problem = ''
  try {
    for (const streams of batchesOf(chosen)) {
      const reply = await api('POST', 'streams/add', {streams})
      added += reply.added.length
      showList(reply)
    }
    location.hash = STREAMS_PAGE
  } catch (error) {
    problem = error.message
  } finally {
    playlistStore.busy = false
  }
  toast(addedText({added, chosen: chosen.length, problem}))
}

const addedText = ({added, chosen, problem}) => {
  if (added === chosen) return `${countText(added, 'stream')} added`
  const reason = problem || (streamsStore.list.length >= streamsStore.limit ? LIST_FULL : '')
  return added ? `${added} of ${countText(chosen, 'stream')} added. ${reason}`.trim() : reason
}

export const batchesOf = (items) => {
  const batches = []
  let used = 0
  for (const {name, address, radio, state} of items) {
    const stream = {name, address, radio, plays: state === 'plays'}
    const size = new TextEncoder().encode(JSON.stringify(stream)).length + 1
    if (!batches.length || used + size > BATCH_CHARACTERS) {
      batches.push([])
      used = 0
    }
    batches.at(-1).push(stream)
    used += size
  }
  return batches
}

export const movedTo = ({list, id, before}) => {
  const moving = list.find((stream) => stream.id === id)
  const others = list.filter((stream) => stream.id !== id)
  return [...others.slice(0, before), moving, ...others.slice(before)]
}

export const saveOrder = async ({kind, list}) => {
  const rest = streamsStore.list.filter((stream) => kindOf(stream) !== kind)
  const numbers = streamsOf(streamsStore.list, kind).map(({number}) => number)
  streamsStore.list = [...rest, ...list.map((stream, index) =>
    ({...stream, number: numbers[index]}))]
  await change('order', {radio: kind === 'radio', ids: list.map(({id}) => id)})
}

export const saveStream = async ({id, name, address}) => {
  const before = streamsStore.list.find((stream) => stream.id === id)
  const moved = address.trim() !== before.address
  const saved = await changeWithPin('change',
    {id, name, ...(moved ? {address: address.trim()} : {})})
  if (!saved) return false
  toast('Saved')
  if (moved) await recheck(id)
  return true
}

export const recheck = (id) => change('recheck', {id}, CHECK_MS)

export const saveLogo = (id, picture) => change('logo', {id, picture})

export const confirmDelete = ({id, name, radio}) => askToConfirm({
  title: `Delete ${name}?`,
  body: `This removes it from ${radio ? 'Radio' : 'Live TV'} on the TV and from your favourites.`,
  action: 'Delete',
  onConfirm: async () => {
    if (!await changeWithPin('delete', {id})) return
    toast(`${name} deleted`)
    location.hash = STREAMS_PAGE
  },
})

export const pictureText = async (file) => {
  const picture = await loadedPicture(file)
  const scale = Math.min(LOGO_WIDTH / picture.naturalWidth, LOGO_HEIGHT / picture.naturalHeight, 1)
  const canvas = document.createElement('canvas')
  canvas.width = Math.max(1, Math.round(picture.naturalWidth * scale))
  canvas.height = Math.max(1, Math.round(picture.naturalHeight * scale))
  canvas.getContext('2d').drawImage(picture, 0, 0, canvas.width, canvas.height)
  return canvas.toDataURL('image/png').split(',')[1]
}

const loadedPicture = (file) => new Promise((resolve, reject) => {
  const reader = new FileReader()
  const picture = new Image()
  const refuse = () => reject(new Error("This picture can't be used. Choose a PNG or JPEG file."))
  reader.onload = () => { picture.src = reader.result }
  reader.onerror = refuse
  picture.onload = () => picture.naturalWidth && picture.naturalHeight ? resolve(picture) : refuse()
  picture.onerror = refuse
  reader.readAsDataURL(file)
})

const checkPlaylist = async (run) => {
  const waiting = playlistStore.items.filter(({state}) => state === 'checking')
  const stillWanted = () => playlistStore.run === run
  const worker = async () => {
    while (waiting.length && stillWanted()) await checkItem(waiting.shift(), stillWanted)
  }
  await Promise.all(Array.from({length: CHECKS_AT_ONCE}, worker))
}

const checkItem = async (item, stillWanted) => {
  const result = await checkOne(item.address, stillWanted)
    .catch(({data}) => ({plays: false, refusal: data?.refusal ?? '',
      reason_short: data?.reason_short ?? NOT_CHECKED}))
  if (!stillWanted()) return
  Object.assign(item, {state: result.plays ? 'plays' : 'silent', chosen: result.plays,
    refusal: result.refusal, reason: result.reason_short,
    radio: result.kind ? result.kind === 'radio' : item.radio})
}

const checkOne = async (address, stillWanted = () => true) => {
  while (true) {
    try {
      return await api('POST', 'streams/check', {address}, CHECK_MS)
    } catch (error) {
      if (error.status !== BUSY || !stillWanted()) throw error
      await new Promise((resolve) => setTimeout(resolve, BUSY_WAIT_MS))
    }
  }
}

const change = async (route, body, timeout) => {
  try {
    showList(await api('POST', `streams/${route}`, body, timeout))
    return true
  } catch (error) {
    toast(error.message)
    await refreshStreams().catch(() => {})
    return false
  }
}

const changeWithPin = async (route, body) => {
  while (true) {
    try {
      showList(await api('POST', `streams/${route}`, body))
      return true
    } catch (error) {
      const wait = error.data?.wait_seconds
      if (wait === undefined) {
        toast(error.message)
        await refreshStreams().catch(() => {})
        return false
      }
      if (wait || error.status !== NEEDS_PIN) {
        toast(waitText(wait || PIN_WAIT_SECONDS))
        return false
      }
      if (body.pin) {
        toast(error.message)
        parental.pin = null
      }
      const pin = await settingsPin('Parental controls block this stream.')
      if (!pin) return false
      body = {...body, pin}
    }
  }
}

const showList = ({streams, limit}) => {
  Object.assign(streamsStore, {list: streams, limit, loaded: true, problem: ''})
  setSettingsSummary('streams', summaryOf(streams))
}
