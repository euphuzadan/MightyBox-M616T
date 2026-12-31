import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const SYDNEY = 'AEST-10AEDT,M10.1.0,M4.1.0/3'
const BIG_SIZE = 5 * 1024 ** 3
const TAIL_MARK = 'TAILMARK'
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-media-'))
const children = []
let base = ''
let token = ''
let key = ''
let mockFreetvboxd = ''
let mockTvheadend = ''

const TS_PACKET = 188
const STOPPED_EARLY_SECONDS = 540

const tsPacket = (ticks) => {
  const packet = Buffer.alloc(TS_PACKET, 0xff)
  packet.set([0x47, 0x02, 0x00, 0x30, 183, 0x10])
  packet.writeUInt32BE(Math.floor(ticks / 2) % 2 ** 32, 6)
  packet[10] = (ticks % 2) << 7
  return packet
}

const tsSpanning = (seconds) => Buffer.concat(
  [0, 1, 2, 3, 4, 5, 6, 7].map((step) => tsPacket(step * 900 + (step < 4 ? 0 : seconds * 90000))))

const makeRecordings = () => {
  const folder = path.join(work, 'root/recordings')
  fs.mkdirSync(path.join(folder, 'Imported'), {recursive: true})
  fs.writeFileSync(path.join(folder, 'Coastal Kitchen.ts'), Buffer.alloc(300000, 7))
  fs.writeFileSync(path.join(folder, 'The Evening News.ts'), tsSpanning(STOPPED_EARLY_SECONDS))
  const big = path.join(folder, 'Imported/Garden Life - S01E02 - 2026-01-05.ts')
  fs.closeSync(fs.openSync(big, 'w'))
  fs.truncateSync(big, BIG_SIZE)
  const fd = fs.openSync(big, 'r+')
  fs.writeSync(fd, TAIL_MARK, BIG_SIZE - TAIL_MARK.length)
  fs.closeSync(fd)
}

const paired = (route, options = {}) =>
  fetch(`${base}${route}`, {...options, headers: {Authorization: `Bearer ${token}`}})

const media = (route, headers = {}) =>
  fetch(`${base}${route}${route.includes('?') ? '&' : '?'}key=${key}`, {headers})

const json = async (url) => (await fetch(url)).json()

const recordings = async () => (await (await paired('/api/v1/recordings')).json()).recordings

const recordingTitled = async (title) =>
  (await recordings()).find((recording) => recording.title === title)

const downloadName = async (id) => {
  const response = await media(`/media/recordings/${id}.ts`, {Range: 'bytes=0-0'})
  await response.body.cancel()
  return response.headers.get('content-disposition').match(/filename="([^"]+)"/)[1]
}

const sydneyDate = (seconds) =>
  new Intl.DateTimeFormat('en-CA', {timeZone: 'Australia/Sydney'}).format(new Date(seconds * 1000))

const liveLinks = async () => (await (await media('/media/playlist.m3u')).text())
  .split('\n').filter((line) => line.includes('/media/channels/'))

const readSome = async (response) => {
  assert.equal(response.status, 200)
  response.reader = response.body.getReader()
  const {value} = await response.reader.read()
  assert.ok(value.length > 0)
}

const streamEnds = async (response, ms = 5000) => {
  const deadline = Date.now() + ms
  try {
    while (Date.now() < deadline) {
      const {done} = await response.reader.read()
      if (done) return true
    }
  } catch {
    return true
  }
  return false
}

const lengthsFile = () => path.join(work, 'recorded-lengths.txt')

const settle = () => new Promise((resolve) => setTimeout(resolve, 300))
const openStreams = async () => (await json(`${mockTvheadend}/mock/streams`)).open
const streamsLeft = async (expected, ms = 5000) => {
  const deadline = Date.now() + ms
  while (await openStreams() !== expected && Date.now() < deadline) await settle()
  return openStreams()
}

before(async () => {
  makeRecordings()
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  mockTvheadend = `http://127.0.0.1:${tvheadendPort}`
  mockFreetvboxd = `http://127.0.0.1:${freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', path.join(work, 'root'), '--lengths-file', lengthsFile(),
    '--tvheadend-port', String(tvheadendPort), '--freetvboxd-port', String(freetvboxdPort)],
    env: {TZ: SYDNEY}})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
  const links = await (await paired('/api/v1/media')).json()
  key = new URL(links.playlist).searchParams.get('key')
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('media links refuse a missing or wrong key and the key opens no API route', async () => {
  const id = (await recordings())[0].uuid
  const missingKey = await fetch(`${base}/media/recordings/${id}.ts`)
  assert.equal(missingKey.status, 401)
  assert.equal((await missingKey.json()).error, 'Open this link from the MightyBox web app')
  assert.equal((await fetch(`${base}/media/recordings/${id}.ts?key=${'0'.repeat(32)}`)).status, 401)
  assert.equal((await fetch(`${base}/api/v1/recordings?key=${key}`)).status, 401)
  const byKey = await fetch(`${base}/media/recordings/${id}.ts?key=${key}`, {method: 'HEAD'})
  assert.equal(byKey.status, 200)
  assert.equal((await paired(`/media/recordings/${id}.ts`, {method: 'HEAD'})).status, 200)
})

test('a byte range past 4 GB returns the right bytes', async () => {
  const id = (await recordingTitled('Garden Life')).uuid
  const tail = await media(`/media/recordings/${id}.ts`, {Range: `bytes=${BIG_SIZE - 8}-`})
  assert.equal(tail.status, 206)
  assert.equal(tail.headers.get('content-range'), `bytes ${BIG_SIZE - 8}-${BIG_SIZE - 1}/${BIG_SIZE}`)
  assert.equal(await tail.text(), TAIL_MARK)
  const suffix = await media(`/media/recordings/${id}.ts`, {Range: 'bytes=-8'})
  assert.equal(await suffix.text(), TAIL_MARK)
  const outside = await media(`/media/recordings/${id}.ts`, {Range: `bytes=${BIG_SIZE}-`})
  assert.equal(outside.status, 416)
})

test('a resumed download matches the file and a changed file restarts from the start', async () => {
  const recording = await recordingTitled('Coastal Kitchen')
  const file = fs.readFileSync(path.join(work, 'root/recordings/Coastal Kitchen.ts'))
  const whole = await media(`/media/recordings/${recording.uuid}.ts`)
  const etag = whole.headers.get('etag')
  assert.equal(Buffer.compare(Buffer.from(await whole.arrayBuffer()), file), 0)
  const rest = await media(`/media/recordings/${recording.uuid}.ts`,
    {Range: 'bytes=1000-', 'If-Range': etag})
  assert.equal(rest.status, 206)
  assert.equal(Buffer.compare(Buffer.from(await rest.arrayBuffer()), file.subarray(1000)), 0)
  const stale = await media(`/media/recordings/${recording.uuid}.ts`,
    {Range: 'bytes=1000-', 'If-Range': '"stale"'})
  assert.equal(stale.status, 200)
  assert.equal(Number(stale.headers.get('content-length')), file.length)
  await stale.body.cancel()
})

test('a recording stopped early lists its recorded length, not the planned one', async () => {
  const stopped = await recordingTitled('The Evening News')
  const planned = await recordingTitled('Coastal Kitchen')
  assert.equal(stopped.duration, STOPPED_EARLY_SECONDS)
  assert.equal(planned.duration, 1800)
  const text = await (await media('/media/playlist.m3u')).text()
  assert.match(text, new RegExp(`#EXTINF:${STOPPED_EARLY_SECONDS} group-title="Recordings",The Evening`))
})

test('the recorded length of each file is kept on disk for the next start', async () => {
  await recordingTitled('The Evening News')
  const evening = path.join(work, 'root/recordings/The Evening News.ts')
  const lines = fs.readFileSync(lengthsFile(), 'utf8').split('\n')
  assert.ok(lines.includes(`${fs.statSync(evening).size} ${STOPPED_EARLY_SECONDS} ${evening}`))
})

test('download names use the local date, the episode, or the imported file name', async () => {
  const kitchen = await recordingTitled('Coastal Kitchen')
  const garden = await recordingTitled('Garden Life')
  assert.equal(await downloadName(kitchen.uuid),
    `Coastal Kitchen - S02E03 - ${sydneyDate(kitchen.start)}.ts`)
  assert.equal(await downloadName(garden.uuid), 'Garden Life - S01E02 - 2026-01-05.ts')
  const news = await recordingTitled('The Evening News')
  assert.equal(await downloadName(news.uuid),
    `The Evening News - S02E04 - Guest Bedroom - ${sydneyDate(news.start)}.ts`)
})

test('the playlist lists live channels and recordings with keyed absolute links', async () => {
  const playlist = await media('/media/playlist.m3u')
  assert.equal(playlist.headers.get('content-disposition'), 'attachment; filename="Freetvbox.m3u"')
  const text = await playlist.text()
  const links = text.split('\n').filter((line) => line.startsWith('http'))
  assert.match(text, /^#EXTM3U\n/)
  assert.match(text, /#EXTINF:-1 group-title="Live TV",9 9HD Sydney/)
  assert.match(text, /#EXTINF:-1 group-title="Radio",200 Double J/)
  assert.match(text, /#EXTINF:1800 group-title="Recordings",Coastal Kitchen - S02E03/)
  assert.ok(links.length > 3)
  assert.ok(links.every((link) => link.startsWith(`${base}/media/`) && link.endsWith(`?key=${key}`)))
})

test('parental controls refuse a locked recording or channel and allow it again', async () => {
  const id = (await recordingTitled('Coastal Kitchen')).uuid
  const channelLink = (await liveLinks())[0]
  const channel = path.basename(new URL(channelLink).pathname, '.ts')
  await json(`${mockFreetvboxd}/mock/parental?uuid=${id}&locked=1`)
  await json(`${mockFreetvboxd}/mock/parental?uuid=${channel}&locked=1`)
  const recording = await media(`/media/recordings/${id}.ts`)
  assert.equal(recording.status, 403)
  assert.match((await recording.json()).error, /Parental controls/)
  assert.equal((await fetch(channelLink)).status, 403)
  await json(`${mockFreetvboxd}/mock/parental?uuid=${id}&locked=0`)
  await json(`${mockFreetvboxd}/mock/parental?uuid=${channel}&locked=0`)
  const allowed = await media(`/media/recordings/${id}.ts`, {method: 'HEAD'})
  assert.equal(allowed.status, 200)
})

const RECHECK_MS = 25000

const lockFor = (uuid, locked) =>
  json(`${mockFreetvboxd}/mock/parental?uuid=${uuid}&locked=${locked}`)

test('a live stream stops within seconds when parental controls start to block it', async () => {
  const link = (await liveLinks())[0]
  const channel = path.basename(new URL(link).pathname, '.ts')
  const live = await fetch(link)
  await readSome(live)
  await lockFor(channel, 1)
  assert.equal(await streamEnds(live, RECHECK_MS), true)
  assert.match((await (await fetch(link)).json()).error, /Parental controls block this/)
  await lockFor(channel, 0)
})

test('a recording that plays elsewhere stops when parental controls start to block it', async () => {
  const id = (await recordingTitled('Garden Life')).uuid
  const playing = await media(`/media/recordings/${id}.ts`)
  await readSome(playing)
  await lockFor(id, 1)
  let read = 0
  const slowly = async () => {
    try {
      while (true) {
        const {done, value} = await playing.reader.read()
        if (done) return true
        read += value.length
        await new Promise((resolve) => setTimeout(resolve, 5))
      }
    } catch {
      return true
    }
  }
  const late = new Promise((resolve) => setTimeout(resolve, RECHECK_MS, false).unref())
  assert.equal(await Promise.race([slowly(), late]), true)
  assert.ok(read < BIG_SIZE)
  await lockFor(id, 0)
})

test('downloads stop at four at once', async () => {
  const id = (await recordingTitled('Garden Life')).uuid
  const held = []
  for (let i = 0; i < 4; i++) held.push(await media(`/media/recordings/${id}.ts`))
  const fifth = await media(`/media/recordings/${id}.ts`)
  assert.equal(fifth.status, 503)
  await fifth.body.cancel()
  for (const response of held) await response.body.cancel()
})

test('one outside live stream: a second channel replaces the first, and the TV takes it back',
  async () => {
    const [first, second] = (await liveLinks()).slice(0, 2)
    const one = await fetch(first)
    await readSome(one)
    const two = await fetch(second)
    await readSome(two)
    assert.equal(await streamEnds(one), true)
    assert.equal(await streamsLeft(1), 1)
    const {channels} = await json(`${mockFreetvboxd}/mock/outside`)
    assert.equal(channels.length, 1)
    assert.equal((await (await paired('/api/v1/media')).json()).live_channel, channels[0])
    assert.equal((await json(`${mockFreetvboxd}/mock/evict`)).evicted, 1)
    assert.equal(await streamEnds(two), true)
    assert.equal(await streamsLeft(0), 0)
    assert.equal((await (await paired('/api/v1/media')).json()).live_channel, '')
  })

test('a live stream that the player closes frees the slot for the next channel', async () => {
  const [first, second] = (await liveLinks()).slice(2, 4)
  const one = await fetch(first)
  await readSome(one)
  await one.reader.cancel()
  assert.equal(await streamsLeft(0), 0)
  const two = await fetch(second)
  await readSome(two)
  await two.reader.cancel()
  assert.equal(await streamsLeft(0), 0)
})

test('the remote page gets answers while four downloads and a live channel run', async () => {
  const id = (await recordingTitled('Garden Life')).uuid
  const held = []
  for (let i = 0; i < 4; i++) held.push(await media(`/media/recordings/${id}.ts`))
  const live = await fetch((await liveLinks())[0])
  await readSome(live)
  const statuses = await Promise.all(Array.from({length: 15}, () =>
    paired('/api/v1/status').then(async (response) => {
      await response.arrayBuffer()
      return response.status
    })))
  assert.deepEqual([...new Set(statuses)], [200])
  for (const response of held) await response.body.cancel()
  await live.reader.cancel()
})

test('outside live streams use a lowest-priority TVHeadend profile, created once', async () => {
  const link = (await liveLinks())[0]
  for (let i = 0; i < 2; i++) {
    const response = await fetch(link)
    await readSome(response)
    await response.reader.cancel()
    await settle()
  }
  const {profiles, created} = await json(`${mockTvheadend}/mock/streams`)
  assert.ok(profiles.length > 0)
  assert.ok(profiles.every((profile) => profile === 'freetvbox-outside'))
  assert.equal(created.filter((name) => name === 'freetvbox-outside').length, 1)
})

test('the status passes the game in play through from freetvboxd', async () => {
  await json(`${mockFreetvboxd}/mock/game?system=megadrive`)
  const status = await (await paired('/api/v1/status')).json()
  assert.deepEqual(status.freetvboxd.game, {system: 'megadrive', paused: false})
  await json(`${mockFreetvboxd}/mock/game`)
  const idle = await (await paired('/api/v1/status')).json()
  assert.equal(idle.freetvboxd.game, null)
})

test('Protect marks a recording in TVHeadend and the list shows it', async () => {
  const recording = await recordingTitled('Coastal Kitchen')
  assert.equal(recording.protected, false)
  const protect = (protectedValue) => paired(`/api/v1/recordings/${recording.uuid}`,
    {method: 'PATCH', body: JSON.stringify({protected: protectedValue})})
  const answer = await protect(true)
  assert.equal(answer.status, 200)
  assert.deepEqual(await answer.json(), {uuid: recording.uuid, protected: true})
  assert.equal((await recordingTitled('Coastal Kitchen')).protected, true)
  const saved = await json(`${mockTvheadend}/api/dvr/entry/grid_finished`)
  assert.equal(saved.entries.find((entry) => entry.uuid === recording.uuid).removal, 2147483647)
  assert.equal((await protect(false)).status, 200)
  assert.equal((await recordingTitled('Coastal Kitchen')).protected, false)
})

test('Protect refuses a bad body or a bad id', async () => {
  const recording = await recordingTitled('Coastal Kitchen')
  const send = (id, body) => paired(`/api/v1/recordings/${id}`, {method: 'PATCH', body})
  assert.equal((await send(recording.uuid, '{"protected":"yes"}')).status, 400)
  assert.equal((await send(recording.uuid, 'not json')).status, 400)
  assert.equal((await send('nothex', '{"protected":true}')).status, 400)
  assert.equal((await send('0'.repeat(32), '{"protected":true}')).status, 404)
})

test('a deleted recording leaves the list, the playlist and the download link', async () => {
  const recording = await recordingTitled('Coastal Kitchen')
  const change = (method, rest) => paired(`/api/v1/recordings/${rest}`, {method})
  const moved = await change('DELETE', recording.uuid)
  assert.equal(moved.status, 200)
  assert.deepEqual(await moved.json(), {moved: recording.uuid})
  assert.equal(await recordingTitled('Coastal Kitchen'), undefined)
  assert.ok(!(await (await media('/media/playlist.m3u')).text()).includes(recording.uuid))
  assert.equal((await media(`/media/recordings/${recording.uuid}.ts`)).status, 404)
  const protect = await paired(`/api/v1/recordings/${recording.uuid}`,
    {method: 'PATCH', body: '{"protected":true}'})
  assert.equal(protect.status, 404)
  const {recordings: deleted} = await (await paired('/api/v1/recordings/deleted')).json()
  assert.deepEqual(deleted.map(({uuid}) => uuid), [recording.uuid])
  assert.ok(deleted[0].deleted_at > 0)
  const kept = await json(`${mockTvheadend}/api/dvr/entry/grid_finished`)
  assert.ok(kept.entries.some(({uuid}) => uuid === recording.uuid), 'TVHeadend keeps the file')
  assert.equal((await change('DELETE', recording.uuid)).status, 404)
  const restored = await change('POST', `${recording.uuid}/restore`)
  assert.deepEqual(await restored.json(), {restored: recording.uuid})
  assert.equal((await recordingTitled('Coastal Kitchen')).uuid, recording.uuid)
})

test('Delete now works only on a recording in Deleted', async () => {
  const recording = await recordingTitled('Garden Life')
  const change = (method, rest) => paired(`/api/v1/recordings/${rest}`, {method})
  assert.equal((await change('DELETE', `deleted/${recording.uuid}`)).status, 404)
  assert.equal((await change('DELETE', 'deleted/nothex')).status, 400)
  assert.equal((await change('POST', `${recording.uuid}/other`)).status, 404)
  await change('DELETE', recording.uuid)
  assert.equal((await change('DELETE', `deleted/${recording.uuid}`)).status, 200)
  const kept = await json(`${mockTvheadend}/api/dvr/entry/grid_finished`)
  assert.ok(!kept.entries.some(({uuid}) => uuid === recording.uuid))
})

test('no list of deleted recordings means no list at all, never a wrong one', async () => {
  await json(`${mockFreetvboxd}/mock/deleted?broken=1`)
  assert.equal((await paired('/api/v1/recordings')).status, 502)
  assert.equal((await media('/media/playlist.m3u')).status, 502)
  await json(`${mockFreetvboxd}/mock/deleted`)
  assert.equal((await paired('/api/v1/recordings')).status, 200)
})
