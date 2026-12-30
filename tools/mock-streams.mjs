import {reasonFields} from './stream-reasons.mjs'

const OWN = [
  ['stream-00000000000000a0', 'Harbour FM', 'https://harbourfm.example/live.mp3', true, 'plays'],
  ['stream-00000000000000a1', 'Night Jazz Radio', 'https://nightjazz.example/stream', true, 'plays'],
  ['stream-00000000000000a2', 'Valley Community Radio', 'https://valley.example/aac', true,
    'silent'],
  ['stream-00000000000000b0', 'Harbour Community TV', 'https://harbourtv.example/live.m3u8', false,
    'plays'],
  ['stream-00000000000000b1', 'City Council Live', 'https://council.example/live.m3u8', false,
    'unchecked'],
]
const CHECK_MS = 60
const PIN = '1234'
const LOGO = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAAFUlEQVR42mNk+M' +
  '9Qz0AEYBxVSF+FAAhKDveksOjmAAAAAElFTkSuQmCC', 'base64')

export const createStreams = ({readBody, sendStatus, calls, seeded}) => {
  let nextId = 0
  const at = (hours, minutes) => Math.floor(new Date().setHours(hours, minutes, 0, 0) / 1000)
  const made = ([id, name, address, radio, state]) => ({id, name, address, radio, state, logo: 0,
    checked_at: state === 'unchecked' ? 0 : at(17, 32),
    silent_since: state === 'silent' ? at(15, 10) : 0,
    ...reasonFields(state === 'silent' ? 'no_response' : '')})
  let list = seeded ? OWN.map(made) : []
  const numbered = () => {
    const next = {true: 900, false: 800}
    return list.map((stream) => ({...stream, number: next[stream.radio]++}))
  }
  let blocked = ''
  const plain = (address) => address.split('#')[0]
  const usable = (address) => /^https?:\/\/[^/]+\./.test(address) &&
    !/^https?:\/\/(10|127|192\.168)\./.test(address)
  const answer = (extra = {}) => ({streams: numbered(), limit: 100, ...extra})
  const routes = {
    check: ({address}) => checkResult(address),
    add: ({streams}) => {
      const added = streams.filter(({address}) => usable(address) &&
        !list.some((own) => plain(own.address) === plain(address)))
        .map(({name, address, radio, plays}) => made([`stream-${String(++nextId).padStart(16, '0')}`,
          name, address, radio, plays ? 'plays' : 'unchecked']))
      list = [...list, ...added]
      return answer({added: added.map(({id}) => id)})
    },
    try: () => ({id: 'stream-00000000000000ff'}),
    change: ({id, name, address}) => {
      list = list.map((stream) => stream.id === id
        ? {...stream, name: name ?? stream.name, address: address ?? stream.address}
        : stream)
      return answer()
    },
    delete: ({id}) => {
      list = list.filter((stream) => stream.id !== id)
      return answer()
    },
    order: ({radio, ids}) => {
      const moved = ids.map((id) => list.find((stream) => stream.id === id))
      list = [...list.filter((stream) => stream.radio !== radio), ...moved]
      return answer()
    },
    recheck: ({id}) => {
      list = list.map((stream) => stream.id === id
        ? {...stream, state: 'plays', checked_at: at(17, 32), silent_since: 0}
        : stream)
      return answer()
    },
    logo: ({id, picture}) => {
      list = list.map((stream) => stream.id === id ? {...stream, logo: picture ? 7 : 0} : stream)
      return answer()
    },
  }
  return async (request, response, url) => {
    const route = url.pathname.slice('/streams'.length + 1)
    if (request.method === 'GET' && route === 'logo') {
      response.writeHead(200, {'Content-Type': 'image/png'})
      return response.end(LOGO)
    }
    if (request.method === 'GET' && !route) return sendStatus(response, 200, answer())
    if (request.method !== 'POST' || (!routes[route] && route !== 'block')) {
      return sendStatus(response, 405, {error: 'Use POST'})
    }
    const body = await readBody(request)
    calls.push({path: `/streams/${route}`, method: 'POST', body})
    const asked = JSON.parse(body)
    if (asked.address && !usable(asked.address)) {
      return sendStatus(response, 400, {error: 'Use an address on the internet that starts with ' +
        'http:// or https://', ...(route === 'check' && reasonFields('address_refused'))})
    }
    if (route === 'block') {
      blocked = asked.id
      return sendStatus(response, 200, answer())
    }
    const guarded = route === 'delete' || (route === 'change' && asked.address)
    if (guarded && blocked && asked.id === blocked && asked.pin !== PIN) {
      return sendStatus(response, 403, {wait_seconds: 0,
        error: asked.pin ? 'Wrong PIN' : 'Type the Settings PIN'})
    }
    if (route === 'check') await new Promise((done) => setTimeout(done, CHECK_MS))
    return sendStatus(response, 200, routes[route](asked))
  }
}

const checkResult = (address) => {
  const result = {plays: false, kind: '', station: '', ...reasonFields('')}
  if (address.includes('/listen')) return {...result, ...reasonFields('web_page')}
  if (address.includes('4k')) return {...result, kind: 'tv', ...reasonFields('video_codec', 'vp9')}
  if (address.includes('hills')) return {...result, ...reasonFields('no_response')}
  if (address.endsWith('list.m3u')) {
    return {...result, ...reasonFields('unreadable'),
      playlist: '#EXTM3U\n#EXTINF:-1,Surf Report 24\nhttps://surf.example/live.mp3\n'}
  }
  const reason = address.match(/\/refused-(\w+)/)?.[1]
  if (reason) return {...result, ...reasonFields(reason)}
  const tv = address.includes('.m3u8')
  return {...result, plays: true, kind: tv ? 'tv' : 'radio',
    station: address.includes('harbourfm') ? 'Harbour FM' : ''}
}
