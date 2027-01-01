import {after, before, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {buildWebApp, startMock, startWebApp} from './programs.mjs'

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-control-'))
const children = []
let base = ''
let token = ''
let freetvboxd = ''

const call = (method, route, body) => fetch(`${base}${route}`, {method,
  headers: {'Authorization': `Bearer ${token}`, 'X-Freetvbox': '1',
    'Content-Type': 'application/json'},
  body: body === undefined ? undefined : JSON.stringify(body)})

const lastCall = async () => (await (await fetch(`${freetvboxd}/mock/control`)).json()).calls.at(-1)

before(async () => {
  const mock = await startMock()
  children.push(mock.child)
  const {tvheadendPort, freetvboxdPort} = mock
  freetvboxd = `http://127.0.0.1:${freetvboxdPort}`
  const binary = await buildWebApp()
  const data = path.join(work, 'data')
  token = execFileSync(binary, ['--data', data, '--new-token', 'test']).toString().trim()
  const web = await startWebApp({args: ['--data', data, '--disk', work,
    '--recordings-root', work, '--tvheadend-port', String(tvheadendPort),
    '--freetvboxd-port', String(freetvboxdPort)]})
  children.push(web.child)
  base = `http://127.0.0.1:${web.port}`
})

after(() => {
  for (const child of children) child.kill()
  fs.rmSync(work, {recursive: true, force: true})
})

test('power: standby relays with the TV switched by default', async () => {
  const response = await call('POST', '/api/v1/power', {state: 'standby'})
  assert.equal(response.status, 200)
  assert.deepEqual(await response.json(), {state: 'standby', changed: true})
  assert.deepEqual(await lastCall(), {path: '/power/standby', tv: '1'})
})

test('power: a quiet wake relays tv=0', async () => {
  const response = await call('POST', '/api/v1/power', {state: 'on', tv: false})
  assert.deepEqual(await response.json(), {state: 'on', changed: true})
  assert.deepEqual(await lastCall(), {path: '/power/wake', tv: '0'})
})

test('power: a second wake changes nothing', async () => {
  const response = await call('POST', '/api/v1/power', {state: 'on'})
  assert.deepEqual(await response.json(), {state: 'on', changed: false})
})

test('power: GET returns the state', async () => {
  const response = await call('GET', '/api/v1/power')
  assert.deepEqual(await response.json(), {state: 'on', changed: false})
})

test('power: a bad state or tv is refused', async () => {
  assert.equal((await call('POST', '/api/v1/power', {state: 'off'})).status, 400)
  assert.equal((await call('POST', '/api/v1/power', {state: 'on', tv: 'yes'})).status, 400)
  assert.equal((await call('POST', '/api/v1/power', {})).status, 400)
})

test('power: a request without a token is refused', async () => {
  const response = await fetch(`${base}/api/v1/power`, {method: 'POST',
    body: JSON.stringify({state: 'on'})})
  assert.equal(response.status, 401)
})

test('settings: GET relays the settings', async () => {
  const response = await call('GET', '/api/v1/settings')
  assert.equal(response.status, 200)
  assert.equal((await response.json()).clock, 12)
})

test('settings: PATCH relays the body and returns the new settings', async () => {
  const response = await call('PATCH', '/api/v1/settings', {clock: 24, tv_control: false})
  assert.equal(response.status, 200)
  const changed = await response.json()
  assert.equal(changed.clock, 24)
  assert.equal(changed.tv_control, false)
  const relayed = await lastCall()
  assert.equal(relayed.method, 'PATCH')
  assert.deepEqual(JSON.parse(relayed.body), {clock: 24, tv_control: false})
})

test('settings: a TV-only setting passes the 403 through', async () => {
  const response = await call('PATCH', '/api/v1/settings', {developer_access: true})
  assert.equal(response.status, 403)
  assert.deepEqual(await response.json(), {error: 'developer_access can only be changed on the TV'})
})

test('settings: an unknown setting passes the 400 through', async () => {
  const response = await call('PATCH', '/api/v1/settings', {brightness: 3})
  assert.equal(response.status, 400)
})

test('settings: a cookie PATCH without the app header is refused', async () => {
  const response = await fetch(`${base}/api/v1/settings`, {method: 'PATCH',
    headers: {Cookie: `ftb_token=${token}`}, body: JSON.stringify({clock: 12})})
  assert.equal(response.status, 403)
})

test('settings lock: the first PIN needs no old PIN', async () => {
  const read = await call('GET', '/api/v1/settings-lock')
  assert.deepEqual(await read.json(), {on: false, wait_seconds: 0, unlocked: true})
  const set = await call('PUT', '/api/v1/settings-lock', {pin: '4821'})
  assert.equal(set.status, 200)
  assert.equal((await set.json()).on, true)
  const relayed = await lastCall()
  assert.equal(relayed.method, 'PUT')
  assert.deepEqual(JSON.parse(relayed.body), {pin: '4821'})
})

test('settings lock: a new PIN needs the old PIN', async () => {
  const missing = await call('PUT', '/api/v1/settings-lock', {pin: '1357'})
  assert.equal(missing.status, 403)
  assert.deepEqual(await missing.json(), {error: 'Type the current Settings PIN', wait_seconds: 0})
  const wrong = await call('PUT', '/api/v1/settings-lock', {pin: '1357', old_pin: '1111'})
  assert.equal(wrong.status, 403)
  assert.deepEqual(await wrong.json(), {error: 'Wrong PIN', wait_seconds: 0})
  const right = await call('PUT', '/api/v1/settings-lock', {pin: '1357', old_pin: '4821'})
  assert.equal(right.status, 200)
  assert.deepEqual(JSON.parse((await lastCall()).body), {pin: '1357', old_pin: '4821'})
})

test('settings lock: turning the lock off needs the old PIN', async () => {
  const missing = await call('DELETE', '/api/v1/settings-lock')
  assert.equal(missing.status, 403)
  const wrong = await call('DELETE', '/api/v1/settings-lock', {old_pin: '4821'})
  assert.deepEqual(await wrong.json(), {error: 'Wrong PIN', wait_seconds: 0})
  const off = await call('DELETE', '/api/v1/settings-lock', {old_pin: '1357'})
  assert.equal(off.status, 200)
  assert.equal((await off.json()).on, false)
  const relayed = await lastCall()
  assert.equal(relayed.method, 'DELETE')
  assert.deepEqual(JSON.parse(relayed.body), {old_pin: '1357'})
})

test('settings lock: a PIN that is not 4 digits never reaches the box', async () => {
  const before = (await lastCall())
  for (const pin of ['123', '12345', '12a4', 1234, '']) {
    const response = await call('PUT', '/api/v1/settings-lock', {pin})
    assert.equal(response.status, 400)
  }
  for (const old_pin of ['123', 1234, '']) {
    assert.equal((await call('PUT', '/api/v1/settings-lock', {pin: '1234', old_pin})).status, 400)
    assert.equal((await call('DELETE', '/api/v1/settings-lock', {old_pin})).status, 400)
  }
  assert.deepEqual(await lastCall(), before)
})

test('settings lock: the routes need the pairing token', async () => {
  const response = await fetch(`${base}/api/v1/settings-lock`, {method: 'DELETE',
    headers: {'X-Freetvbox': '1'}})
  assert.equal(response.status, 401)
})

test('restart: relays to the box', async () => {
  const response = await call('POST', '/api/v1/restart')
  assert.deepEqual(await response.json(), {restarting: true})
  assert.equal((await lastCall()).path, '/restart')
})

test('guide update: relays to the box', async () => {
  const response = await call('POST', '/api/v1/guide/update')
  assert.deepEqual(await response.json(), {updating: true})
  assert.equal((await lastCall()).path, '/guide/update')
})

test('sleep timer: set, read and clear', async () => {
  const set = await call('POST', '/api/v1/sleep-timer', {minutes: 60})
  assert.deepEqual(await set.json(), {minutes: 60, minutes_left: 60})
  assert.deepEqual(JSON.parse((await lastCall()).body), {minutes: 60})
  assert.equal((await (await call('GET', '/api/v1/sleep-timer')).json()).minutes, 60)
  const cleared = await call('DELETE', '/api/v1/sleep-timer')
  assert.deepEqual(await cleared.json(), {minutes: 0, minutes_left: 0})
  assert.equal((await call('POST', '/api/v1/sleep-timer', {minutes: 45})).status, 400)
})

const guideEvents = async () => {
  const now = Math.floor(Date.now() / 1000)
  const guide = await (await call('GET', `/api/v1/guide?from=${now}&to=${now + 20 * 3600}`)).json()
  return {now: guide.now, events: guide.events}
}

test('reminders: an event id becomes a full reminder on the box', async () => {
  const {now, events} = await guideEvents()
  const later = events.find((event) => event.start > now + 3600)
  const response = await call('POST', '/api/v1/reminders', {event_id: later.id})
  assert.equal(response.status, 200)
  const sent = JSON.parse((await lastCall()).body)
  assert.equal(sent.event_id, later.id)
  assert.equal(sent.start, later.start)
  assert.equal(sent.title, later.title)
  assert.ok(sent.channel_uuid)
  assert.ok(sent.channel_number > 0)
  const {reminders} = await (await call('GET', '/api/v1/reminders')).json()
  assert.ok(reminders.some((item) => item.event_id === later.id))
  const removed = await call('DELETE', `/api/v1/reminders/${later.id}`)
  assert.equal(removed.status, 200)
  assert.equal((await lastCall()).path, `/reminders/${later.id}`)
  assert.equal((await call('DELETE', `/api/v1/reminders/${later.id}`)).status, 404)
})

test('reminders: a programme on air now is refused', async () => {
  const {now, events} = await guideEvents()
  const onAir = events.find((event) => event.start <= now && event.stop > now)
  const response = await call('POST', '/api/v1/reminders', {event_id: onAir.id})
  assert.equal(response.status, 409)
  assert.deepEqual(await response.json(), {error: 'That programme has already started'})
})

test('reminders: a bad or unknown event id is refused', async () => {
  assert.equal((await call('POST', '/api/v1/reminders', {event_id: 'x'})).status, 400)
  assert.equal((await call('POST', '/api/v1/reminders', {event_id: 999999})).status, 404)
  assert.equal((await call('DELETE', '/api/v1/reminders/abc')).status, 404)
})

test('favourites: read and replace the ordered list', async () => {
  const read = await (await call('GET', '/api/v1/favourites')).json()
  assert.deepEqual(read.channels.map((channel) => channel.number), [9, 2])
  const response = await call('PUT', '/api/v1/favourites', {channels: [7, 9]})
  assert.deepEqual((await response.json()).channels.map((channel) => channel.number), [7, 9])
  assert.deepEqual(JSON.parse((await lastCall()).body), {channels: [7, 9]})
  const ids = ['stream-00000000000000a0', read.channels[0].uuid]
  const byId = await call('PUT', '/api/v1/favourites', {channels: ids})
  assert.deepEqual((await byId.json()).channels.map((channel) => channel.uuid), ids)
  assert.deepEqual(JSON.parse((await lastCall()).body), {channels: ids})
})

test('audio: lists the tracks and chooses one by index', async () => {
  const tracks = await (await call('GET', '/api/v1/audio')).json()
  assert.equal(tracks.tracks.length, 2)
  const response = await call('POST', '/api/v1/audio', {index: 1})
  assert.equal(response.status, 200)
  assert.equal((await lastCall()).path, '/audio/1')
  assert.equal((await call('POST', '/api/v1/audio', {index: 2})).status, 404)
  assert.equal((await call('POST', '/api/v1/audio', {index: -1})).status, 400)
})

test('watch: relays the channel and the TV choice', async () => {
  const response = await call('POST', '/api/v1/watch', {channel: 9, tv: false})
  assert.equal(response.status, 200)
  const relayed = await lastCall()
  assert.equal(relayed.path, '/watch')
  assert.deepEqual(JSON.parse(relayed.body), {channel: 9, tv: false})
})

test('control routes need the pairing token', async () => {
  for (const [method, route] of [['POST', '/api/v1/restart'], ['GET', '/api/v1/favourites'],
    ['POST', '/api/v1/watch'], ['GET', '/api/v1/reminders'], ['DELETE', '/api/v1/sleep-timer']]) {
    const response = await fetch(`${base}${route}`, {method})
    assert.equal(response.status, 401, `${method} ${route}`)
  }
})

test('keys: each freetvboxd refusal keeps its own message', async () => {
  const expected = [['0x404', 404, 'That key is not set up on this box'],
    ['0x409', 409, 'No TV screen on this box'], ['0x503', 503, 'The TV did not take the volume key']]
  for (const [code, status, error] of expected) {
    const response = await call('POST', `/api/v1/keys/${code}`)
    assert.equal(response.status, status, code)
    assert.deepEqual(await response.json(), {error}, code)
  }
  assert.equal((await call('POST', '/api/v1/keys/nosuchkey')).status, 404)
})

test('keys: a volume tap returns at once, and its answer is asked apart from it', async () => {
  const answer = async () => (await call('GET', '/api/v1/keys/answer')).json()
  assert.deepEqual(await answer(), {answer: 'sent'})
  await fetch(`${freetvboxd}/mock/refuse-volume?on=1`)
  const tapped = await call('POST', '/api/v1/keys/volup')
  const refused = await answer()
  await fetch(`${freetvboxd}/mock/refuse-volume?on=0`)
  assert.equal(tapped.status, 200)
  assert.deepEqual(refused, {answer: 'refused'})
  assert.equal((await fetch(`${base}/api/v1/keys/answer`)).status, 401)
})

test('keys: the game pad marks a tap and a held button', async () => {
  for (const press of ['tap', 'held']) {
    const response = await call('POST', `/api/v1/keys/left/${press}`)
    assert.equal(response.status, 200, press)
    assert.deepEqual(await response.json(), {sent: 'left'}, press)
  }
  assert.equal((await call('POST', '/api/v1/keys/left/twice')).status, 404)
  assert.equal((await call('POST', '/api/v1/keys/left/')).status, 404)
})

test('reminders: event id 0 is refused', async () => {
  assert.equal((await call('DELETE', '/api/v1/reminders/0')).status, 404)
})

test('guide: carries both favourites switches from the box status', async () => {
  const guide = await (await call('GET', '/api/v1/guide')).json()
  assert.equal(guide.favourites_only, false)
  assert.equal(guide.favourites_only_radio, false)
  await call('PATCH', '/api/v1/settings', {favourites_only_radio: true})
  const changed = await (await call('GET', '/api/v1/guide')).json()
  assert.equal(changed.favourites_only, false)
  assert.equal(changed.favourites_only_radio, true)
  await call('PATCH', '/api/v1/settings', {favourites_only_radio: false})
})

const CHANNEL = 'e2eea9dda2f8a7dbc983e4e82150f676'

test('parental: reads the state from the box', async () => {
  const response = await call('GET', '/api/v1/parental')
  assert.equal(response.status, 200)
  assert.deepEqual(await response.json(), {lock_on: false, active: false, wait_seconds: 0,
    rating_limit: 'none', unrated_needs_pin: false, pin_needed: 'always', pin_from: '06:00',
    pin_until: '20:30', unlock_minutes: 0, blocked_channels: []})
})

test('parental: a block with the lock off passes the 409 through', async () => {
  const response = await call('PATCH', '/api/v1/parental',
    {channel: {uuid: CHANNEL, blocked: true}})
  assert.equal(response.status, 409)
  assert.equal((await response.json()).error, 'Set a Settings PIN first')
})

test('parental: with the lock on, the PIN goes to the box and a wrong PIN is refused', async () => {
  await call('PUT', '/api/v1/settings-lock', {pin: '4821'})
  const missing = await call('PATCH', '/api/v1/parental', {rating_limit: 'pg'})
  assert.equal(missing.status, 403)
  const wrong = await call('PATCH', '/api/v1/parental', {pin: '1111', rating_limit: 'pg'})
  assert.equal(wrong.status, 403)
  assert.deepEqual(await wrong.json(), {error: 'Wrong PIN', wait_seconds: 0})
  const right = await call('PATCH', '/api/v1/parental',
    {pin: '4821', rating_limit: 'pg', channel: {uuid: CHANNEL, blocked: true}})
  assert.equal(right.status, 200)
  const state = await right.json()
  assert.equal(state.active, true)
  assert.equal(state.rating_limit, 'pg')
  assert.deepEqual(state.blocked_channels, [CHANNEL])
  const relayed = await lastCall()
  assert.equal(relayed.method, 'PATCH')
  assert.equal(JSON.parse(relayed.body).pin, '4821')
  await call('PATCH', '/api/v1/parental',
    {pin: '4821', rating_limit: 'none', channel: {uuid: CHANNEL, blocked: false}})
  await call('DELETE', '/api/v1/settings-lock', {old_pin: '4821'})
})

test('parental: the routes need the pairing token', async () => {
  const response = await fetch(`${base}/api/v1/parental`, {headers: {'X-Freetvbox': '1'}})
  assert.equal(response.status, 401)
})

test('kids menu: with no PIN set a change needs none, and the lock asks for one', async () => {
  const state = await (await call('GET', '/api/v1/kids-menu')).json()
  assert.deepEqual([state.opens, state.locked, state.locked_now], ['from_menu', false, false])
  assert.equal(state.bedtime_weekdays, '19:30')
  const change = {series: {title: 'Bluey', chosen: true}}
  const unlocked = await call('PATCH', '/api/v1/kids-menu', change)
  assert.deepEqual([unlocked.status, (await unlocked.json()).series], [200, ['Bluey']])
  const early = await call('PATCH', '/api/v1/kids-menu', {bedtime: true})
  assert.deepEqual([early.status, (await early.json()).error], [409, 'Turn on the lock first'])
  const noPin = await call('PATCH', '/api/v1/kids-menu', {locked: true})
  assert.deepEqual([noPin.status, (await noPin.json()).error], [409, 'Set a Settings PIN first'])
  await call('PUT', '/api/v1/settings-lock', {pin: '4821'})
  assert.equal((await call('PATCH', '/api/v1/kids-menu', change)).status, 403)
  const right = await call('PATCH', '/api/v1/kids-menu', {locked: true, pin: '4821'})
  assert.deepEqual([right.status, (await right.json()).locked_now], [200, true])
})

test('kids menu: opens with no PIN, and leaving the locked menu or more time needs it', async () => {
  const opened = await call('POST', '/api/v1/kids-menu/open')
  assert.equal((await opened.json()).now.phase, 'open')
  assert.equal((await call('POST', '/api/v1/kids-menu/leave', {pin: '1111'})).status, 403)
  assert.equal((await call('POST', '/api/v1/kids-menu/extra-time', {minutes: 15})).status, 403)
  const more = await call('POST', '/api/v1/kids-menu/extra-time', {minutes: 15, pin: '4821'})
  assert.equal(more.status, 200)
  const relayed = await lastCall()
  assert.equal(relayed.path, '/kids-menu/extra-time')
  assert.deepEqual(JSON.parse(relayed.body), {minutes: 15, pin: '4821'})
  const left = await call('POST', '/api/v1/kids-menu/leave', {pin: '4821'})
  assert.equal((await left.json()).now.phase, 'full_menu')
  await call('DELETE', '/api/v1/settings-lock', {old_pin: '4821'})
})

test('recording lock: relays one recording to the box check', async () => {
  const [recording] = (await (await call('GET', '/api/v1/recordings')).json()).recordings
  await fetch(`${freetvboxd}/mock/parental?uuid=${recording.uuid}&locked=1`)
  const locked = await call('GET', `/api/v1/recordings/${recording.uuid}/locked`)
  assert.equal(locked.status, 200)
  assert.deepEqual(await locked.json(), {locked: true})
  await fetch(`${freetvboxd}/mock/parental?uuid=${recording.uuid}&locked=0`)
  const open = await call('GET', `/api/v1/recordings/${recording.uuid}/locked`)
  assert.deepEqual(await open.json(), {locked: false})
})

test('next airing: finds it, and records it on POST', async () => {
  const [recording] = (await (await call('GET', '/api/v1/recordings')).json()).recordings
  assert.equal(recording.damaged, false)
  assert.equal(recording.data_errors, 0)
  const route = `/api/v1/recordings/${recording.uuid}/next-airing`
  const found = await (await call('GET', route)).json()
  assert.ok(found.event_id > 0)
  assert.equal(found.requested, false)
  assert.equal((await (await call('POST', route)).json()).requested, true)
  assert.equal((await call('GET', `/api/v1/recordings/${'0'.repeat(32)}/next-airing`)).status, 404)
  assert.equal((await fetch(`${base}${route}`, {headers: {'X-Freetvbox': '1'}})).status, 401)
})

test('recording lock: a bad id or a bad path never reaches the box', async () => {
  for (const route of ['not-a-uuid/locked', `${'a'.repeat(32)}/open`, `${'A'.repeat(32)}/locked`]) {
    const response = await call('GET', `/api/v1/recordings/${route}`)
    assert.equal(response.status, 404, route)
  }
})
