import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import './vue-runtime.mjs'
import {SETTING_SECTIONS, choicesFor, livePauseGigabytes, rowChoices, sectionsOf, shownRows,
  valueText} from '../web/settings-rows.js'
import {SETTINGS_GROUPS} from '../web/settings-routes.js'

const {blockableChannels, hourChoices, limitLabel, parentalSummary} =
  await import('../web/parental.js')
const {pinAskProblem, waitText} = await import('../web/pin-ask.js')

const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const settingsApi = readFileSync(path.join(repo, 'freetvboxd/settings_api.c'), 'utf8')

const KINDS = {FIELD_SWITCH: 'boolean', FIELD_CHOICE: 'number', FIELD_NAMED: 'string', FIELD_BUTTON: 'string'}

const serverFields = () => new Map([...settingsApi.matchAll(
  /\{\s*"(\w+)", (FIELD_\w+), ([01]), (?:NAMED\((\w+)\)|NULL, 0),?\s*\}/g)]
  .map(([, name, kind, writable, list]) => [name, {kind, writable: writable === '1',
    names: list && namesOf(list)}]))

const namesOf = (list) => {
  const body = new RegExp(`${list}\\[\\] = \\{([^}]*)\\}`).exec(settingsApi)[1]
  return [...body.matchAll(/"([^"]+)"/g)].map(([, name]) => name)
}

const tvOnlyNames = () => namesOf('tv_only_names')

const rows = SETTING_SECTIONS.flatMap(({rows: sectionRows}) => sectionRows)

test('the preview keeps the saved menu title value and marks automatic updates unavailable', () => {
  const menu = rows.find(({name}) => name === 'menu_title')
  assert.equal(valueText(menu, 'freetvbox'), 'MightyBox')
  const updates = rows.find(({name}) => name === 'auto_update')
  assert.equal(updates.label, 'Automatic updates')
  assert.equal(updates.disabled, true)
  assert.match(updates.note, /Unavailable in the MightyBox source preview/)
})

test('restart and rollback identify MightyBox and warn about unverified recovery', async (t) => {
  const {wireSettings} = await import('../web/settings.js')
  const {confirmRestore} = await import('../web/stores/settings.js')
  const nodes = {restart: new EventTarget(), confirm: new EventTarget()}
  nodes.confirm.showModal = () => { nodes.confirm.open = true }
  globalThis.document = {addEventListener: () => {}, getElementById: (id) => (nodes[id] ??= {})}
  t.after(() => { delete globalThis.document })
  wireSettings()
  nodes.restart.dispatchEvent(new Event('click'))
  assert.equal(nodes.confirm.open, true)
  assert.equal(nodes['confirm-title'].textContent, 'Restart MightyBox?')
  nodes.confirm.open = false
  nodes.confirm.dispatchEvent(new Event('close'))
  confirmRestore({previous: '1.0.16-mighty'})
  assert.equal(nodes.confirm.open, true)
  assert.equal(nodes['confirm-title'].textContent, 'Restore version 1.0.16-mighty?')
  assert.equal(nodes['confirm-body'].textContent,
    'Rollback restarts MightyBox. Recovery has not been verified for this preview. ' +
    'Back up your recordings and settings first.')
})

test('every Settings row names a setting the box knows', () => {
  const fields = serverFields()
  const known = new Set([...fields.keys(), ...tvOnlyNames()])
  for (const row of rows) assert.ok(known.has(row.name), row.name)
  assert.equal(new Set(rows.map(({name}) => name)).size, rows.length, 'no setting shows twice')
})

test('a row the box refuses from the web app shows as a TV-only row', () => {
  const fields = serverFields()
  for (const row of rows) {
    const field = fields.get(row.name)
    const writable = field ? field.writable : false
    assert.equal(!row.tvOnly, writable, row.name)
  }
})

test('every choice sends the value type the box reads', () => {
  const fields = serverFields()
  for (const row of rows.filter(({tvOnly}) => !tvOnly)) {
    const {kind, names} = fields.get(row.name)
    const values = row.choices ? row.choices.map(([value]) => value) : [true, false]
    const type = row.choices && kind === 'FIELD_SWITCH' ? 'boolean' : KINDS[kind]
    for (const value of values) assert.equal(typeof value, type, `${row.name} ${value}`)
    if (names) assert.deepEqual([...values].sort(), [...names].sort(), row.name)
  }
})

test('each section belongs to a group, and each group but Kids shows rows', () => {
  const groups = SETTINGS_GROUPS.map(({key}) => key)
  for (const section of SETTING_SECTIONS) assert.ok(groups.includes(section.group))
  for (const group of groups) {
    assert.equal(sectionsOf(group).length > 0, group !== 'kids-menu', group)
  }
})

test('a value the table does not list still shows, so the select never lies', () => {
  const keep = rows.find(({name}) => name === 'keep_episodes')
  assert.equal(choicesFor(keep, 7).at(-1)[0], 7)
  assert.equal(choicesFor(keep, 3), keep.choices)
  assert.equal(valueText(keep, 3), 'Newest 3')
  assert.equal(valueText(rows.find(({name}) => name === 'subtitles'), true), 'On')
})

test('an extra button shows only after the TV has learnt it', () => {
  const section = SETTING_SECTIONS.find(({title}) => title === 'Remote buttons')
  const names = (values) => shownRows(section, values).map(({name}) => name)
  assert.deepEqual(names({}), ['netflix_button', 'apps_button'])
  assert.deepEqual(names({extra_button_2: 'nothing'}),
    ['netflix_button', 'apps_button', 'extra_button_2'])
})

test('a remote button offers the places, then the favourite channels', () => {
  const row = rows.find(({name}) => name === 'netflix_button')
  const channels = [{uuid: 'a1', number: 2, name: 'ABC TV'},
    {uuid: 'b2', number: 201, name: 'ABC Classic', radio: true}]
  const choices = rowChoices({row, value: 'guide', channels})
  assert.deepEqual(choices.at(-1), ['channel:a1', '2 ABC TV'])
  assert.equal(choices.length, row.choices.length + 1, 'radio stations are left out')
  assert.equal(rowChoices({row, value: 'channel:c3', channels}).at(-1)[0], 'channel:c3',
    'a channel that is not a favourite now still shows')
})

test('Playback holds the skip lengths, the next episode and live pause, before Ad breaks', () => {
  const titles = sectionsOf('recordings').map(({title}) => title)
  const at = titles.indexOf('Playback')
  assert.equal(titles[at + 1], 'Ad break detection')
  assert.deepEqual(sectionsOf('recordings')[at].rows.map(({name}) => name),
    ['skip_back_seconds', 'skip_forward_seconds', 'play_next_episode', 'live_pause_hours'])
})

test('the network symbol row is the last one in Network, with the name of the TV row', () => {
  const row = sectionsOf('network').at(-1).rows.at(-1)
  const tv = readFileSync(path.join(repo, 'ui/ui_settings.c'), 'utf8')
  assert.equal(row.name, 'network_symbol_always')
  assert.ok(tv.includes(`{"${row.label}", LEVEL_NETWORK_SYMBOL, network_symbol_summary},\n  }},`))
  assert.equal(valueText(row, true), 'On')
})

test('the picture in picture focus border row is the last one in Picture, named as on the TV', () => {
  const row = sectionsOf('picture-and-sound').find(({title}) => title === 'Picture').rows.at(-1)
  const tv = readFileSync(path.join(repo, 'ui/ui_settings.c'), 'utf8')
  assert.equal(row.name, 'pip_focus_border')
  assert.ok(tv.includes(`{"${row.label}", LEVEL_PIP_FOCUS_BORDER, pip_focus_border_summary},\n  }},`))
  assert.deepEqual([valueText(row, true), valueText(row, false)], ['On', 'Off'])
})

test('a box that Fetch left at 4K shows 4K and no choice', () => {
  const [chosen, now] = ['resolution', 'resolution_now'].map((wanted) =>
    rows.find(({name}) => name === wanted))
  assert.deepEqual([valueText(chosen, 'unchosen'), valueText(now, '4k')], ['Not chosen', '4K'])
  assert.equal(valueText(rows.find(({name}) => name === 'picture_rate'), 24), '24 Hz')
})

test('the skip and live pause choices match the box', () => {
  const listOf = (file, name) => JSON.parse(new RegExp(`${name} \\{([^}]*)\\}`)
    .exec(readFileSync(path.join(repo, file), 'utf8'))[1].replace(/^/, '[').replace(/$/, ']'))
  const valuesOf = (wanted) => rows.find(({name}) => name === wanted).choices.map(([value]) => value)
  const skips = listOf('ui/ui_playback_rules.h', 'UI_SKIP_CHOICES')
  assert.deepEqual(valuesOf('skip_back_seconds'), skips)
  assert.deepEqual(valuesOf('skip_forward_seconds'), skips)
  assert.deepEqual(valuesOf('live_pause_hours'),
    listOf('freetvboxd/timeshift_rules.h', 'TIMESHIFT_HOUR_CHOICES'))
})

test('live pause shows the disk space from the measured size of an hour', () => {
  assert.deepEqual([1, 2, 4].map((hours) => livePauseGigabytes(hours, 1.57)), [2, 4, 7])
  assert.equal(livePauseGigabytes(2, undefined), 5, 'no recording measured yet: 2GB an hour')
  const row = rows.find(({name}) => name === 'live_pause_hours')
  assert.deepEqual(rowChoices({row, value: 2, channels: [], gigabytesPerHour: 1.57})[1],
    [2, 'Up to 2 hours, about 4GB'])
})

test('the parental summary matches the TV row', () => {
  const state = {active: true, rating_limit: 'none', blocked_channels: []}
  assert.equal(parentalSummary(null), '')
  assert.equal(parentalSummary({...state, active: false}), 'Off')
  assert.equal(parentalSummary({...state, rating_limit: 'pg'}), 'PG and below')
  assert.equal(parentalSummary({...state, blocked_channels: ['a', 'b']}), '2 blocked')
  assert.equal(limitLabel('m'), 'M and below')
  assert.equal(limitLabel('ma15'), 'MA15+ and below')
})

test('the hours offer every 15 minutes except the other time, on the chosen clock', () => {
  const choices = hourChoices({clock: 12, other: '20:30'})
  assert.equal(choices.length, 95)
  assert.deepEqual(choices[0], ['00:00', '12:00am'])
  assert.deepEqual(choices.find(([time]) => time === '12:15'), ['12:15', '12:15pm'])
  assert.deepEqual(hourChoices({clock: 24, other: '00:00'}).at(-1), ['23:45', '23:45'])
})

test('the PIN prompt checks the digits, and the copy when it asks twice', () => {
  assert.equal(pinAskProblem({pin: '0428', twice: false}), '')
  assert.equal(pinAskProblem({pin: '04a8', twice: false}), 'Type 4 digits.')
  assert.equal(pinAskProblem({pin: '0428', again: '0429', twice: true}), 'The PINs do not match.')
  assert.equal(pinAskProblem({pin: '0428', again: '0428', twice: true}), '')
})

test('the wait after wrong PINs reads in whole minutes or seconds', () => {
  assert.equal(waitText(30), 'Too many wrong PINs. Try again in 30 seconds.')
  assert.equal(waitText(61), 'Too many wrong PINs. Try again in 2 minutes.')
  assert.equal(waitText(900), 'Too many wrong PINs. Try again in 15 minutes.')
})

test('Blocked channels lists every channel that is not hidden, by number', () => {
  const channels = [{number: 9, name: 'Nine'}, {number: 2, name: 'ABC'},
    {number: 7, name: 'Seven', hidden: true}]
  assert.deepEqual(blockableChannels(channels).map(({number}) => number), [2, 9])
})

test('the web app names the Watchlist and TV power choices as the TV does', () => {
  const rowOf = (wanted) => rows.find(({name}) => name === wanted)
  const tvSource = ['ui_settings.c', 'ui_recording_rules.c']
    .map((file) => readFileSync(path.join(repo, 'ui', file), 'utf8')).join('')
  const shown = [rowOf('tv_control'), rowOf('follow_tv_standby')]
    .flatMap(({label, note}) => [label, note.replace(/\.$/, '')])
  const watchlist = rowOf('watch_channels').choices.map(([, text]) => text)
  for (const text of [...shown, ...watchlist]) assert.ok(tvSource.includes(`"${text}"`), text)
})

test('the remote rows have the names and the order of the TV', () => {
  const tvSource = readFileSync(path.join(repo, 'ui', 'ui_settings.c'), 'utf8')
  const labels = ['bluetooth', 'voice_search', 'tv_remote', 'remote_learning']
    .map((wanted) => rows.find(({name}) => name === wanted).label)
  const shown = rows.map(({label}) => label).filter((label) => labels.includes(label))
  assert.deepEqual(shown, labels)
  const places = labels.map((label) => tvSource.indexOf(`    {"${label}", LEVEL_`))
  assert.ok(places.every((place) => place > 0))
  assert.deepEqual(places, [...places].sort((a, b) => a - b))
})
