import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {channelsSeenCommand, fetchSourceOf, installSourcesOn, keptCountCommand, laterSources, laterSummary, parseKeptCounts}
  from '../src/install-choices.js'
import {friendlyTime} from '../src/friendly-time.js'

const sources = ({favourites = [], rating, captions} = {}) => ({
  seriesTags: [{name: 'Gardening Australia'}, {name: ''}, {name: 'Landline'}],
  localSettings: {GEN2_FAVORITE_CHANNELS: favourites, STB_RATING: rating,
    ...(captions ? {CAPTIONS: {language: captions}} : {})},
  userEnv: {}, output: {},
})

test('the Fetch data read at Check becomes one source with its counts', () => {
  assert.deepEqual(fetchSourceOf({sources: sources({favourites: [1, 2, 3], rating: 40,
    captions: 'English'}), recordings: 32, fetchPin: true}), {recordings: 32, series: 2,
    favourites: 3, hasSettings: true, hasParentalLock: true})
})

test('no PIN or the lock off on Fetch gives no parental lock, and nothing at all gives no source', () => {
  const lock = (options) => fetchSourceOf({recordings: 0, ...options}).hasParentalLock
  assert.equal(lock({sources: sources({rating: 40}), fetchPin: false}), false)
  assert.equal(lock({sources: sources({rating: 70}), fetchPin: true}), false)
  assert.equal(fetchSourceOf({sources: {...sources(), seriesTags: []}, recordings: 0,
    fetchPin: false}), null)
})

test('kept sets list newest first with what is left in each', () => {
  const sets = (text) => parseKeptCounts(text).map(({id, recordings, hasSettings, isRest}) =>
    [id.slice(4, 8), recordings, hasSettings, isRest])
  assert.deepEqual(sets('kept 202612012000 3\nkept 202612212140   12\njunk\nrestored\n'),
    [['1221', 12, true, false], ['1201', 3, true, false]])
  assert.deepEqual(sets('kept 202612212140 0 settings\nkept 202612202140 4 recordings\n' +
    'kept 202612192140 0 rest\nkept 202612182140 0 rest empty\n'),
  [['1221', 0, true, false], ['1220', 4, false, false], ['1219', 0, true, true]])
  assert.deepEqual(sets('kept 202612212140 0 rest\nkept 202612012000 3\nrestored 202612212140\n'),
    [['1221', 0, true, true], ['1201', 3, true, false]])
})

test('the box counts what is left in a set the same way as the installer', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'kept-count-'))
  const folder = path.join(root, 'tmp/sda1/freetvbox-kept')
  const make = (id, text) => {
    fs.mkdirSync(path.join(folder, id, 'recordings'), {recursive: true})
    fs.writeFileSync(path.join(folder, id, 'recordings/a.ts'), '')
    fs.writeFileSync(path.join(folder, id, 'settings.txt'), text)
  }
  make('202612212140', 'freetvbox-kept-settings 1\nfile settings.conf\n|a=1\nend\n')
  make('202612202140', 'freetvbox-kept-settings 1\nleft recordings\nfile channel/a\n|{}\nend\n')
  make('202612192140', 'freetvbox-kept-settings 1\nrest 1\nend\n')
  const held = path.join(folder, '202612212140', 'fetch-relink-hold/entry')
  fs.mkdirSync(held, {recursive: true})
  for (const name of ['b.ts', 'c.mpg', 'b.edl', 'entry.json']) fs.writeFileSync(path.join(held, name), '')
  const {stdout} = spawnSync('sh', ['-c', keptCountCommand().replaceAll('/tmp/sda1', `${root}/tmp/sda1`)],
    {encoding: 'utf8'})
  assert.deepEqual(parseKeptCounts(stdout).map(({recordings, hasSettings}) => [recordings, hasSettings]),
    [[3, true], [1, false]])
  fs.rmSync(root, {recursive: true})
})

test('the newest kept set is the last install, an older one an earlier install, and every set has its recordings', async () => {
  const shell = {run: async (command) => ({code: 0, output: command.includes('freetvbox-kept')
    ? 'kept 202612012000 3\nkept 202612212140 12\n' : ''})}
  const {lastInstall, isUnread} = await installSourcesOn({shell, mac: null})
  const saved = new Date('2026-12-21T21:40:00Z')
  const earlier = new Date('2026-12-01T20:00:00Z')
  assert.deepEqual(lastInstall, {id: '202612212140', recordings: 15, sets: [
    {id: '202612212140', recordings: 12, hasSettings: true},
    {id: '202612012000', recordings: 3, hasSettings: false}], savedOn: friendlyTime(saved),
    savedAt: saved.getTime(), isOnComputer: false, hasSettings: true, isRest: false,
    earlier: [{id: '202612012000', savedOn: friendlyTime(earlier), savedAt: earlier.getTime(),
      isOnComputer: false, hasSettings: true, isRest: false}]})
  assert.equal(isUnread, false)
})

test('a hard drive that does not answer is unread, not empty', async () => {
  const shell = {run: async () => { throw new Error('The connection to the box dropped.') }}
  assert.deepEqual(await installSourcesOn({shell, mac: null}),
    {lastInstall: null, fetch: null, file: null, isUnread: true, hasChannels: null})
})

const plan = (changes = {}) => ({source: 'websql', recordings: [], series: [], favourites: [],
  existingFavourites: [], settings: [], parental: {action: 'skip'}, ...changes})
const channel = {uuid: 'c'}

test('later, only what is left is offered', () => {
  const {fetch, lastInstall, isLater} = laterSources({sets: [
    {id: '202612212140', recordings: 0, hasSettings: true, isRest: true, onBox: true},
    {id: '202612012000', recordings: 3, hasSettings: false, onBox: true},
    {id: '202611012000', recordings: 0, hasSettings: false, onBox: true}],
  plan: plan({recordings: [{}, {}], series: [{action: 'create'}, {action: 'skip'}],
    favourites: [{channel}, {channel: null}], existingFavourites: ['a', 'b', 'c'],
    settings: [{action: 'keep'}], parental: {action: 'import'}})})
  assert.deepEqual(fetch, {recordings: 2, series: 1, favourites: 1, hasSettings: false,
    hasParentalLock: true, ownFavourites: 3})
  assert.deepEqual([lastInstall.isRest, lastInstall.recordings, isLater], [true, 3, true])
  assert.deepEqual(lastInstall.sets.map(({id}) => id), ['202612212140', '202612012000'])
})

test('favourites that the person has are nothing left to bring in', () => {
  const later = (changes) => laterSources({sets: [], plan: plan(changes)})
  assert.equal(later({favourites: [{channel}], existingFavourites: ['a']}).fetch, null)
  assert.equal(laterSummary(later({recordings: [{}]})), 'Still on the hard drive: 1 Fetch recording.')
  assert.equal(laterSources({sets: [], plan: {source: 'none'}}).fetch, null)
})

test('the check for channels sees one in the current and in the old folder, and none on a new drive', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'channels-seen-'))
  const seen = () => spawnSync('sh', ['-c', channelsSeenCommand().replaceAll('/tmp/sda1', root)], {encoding: 'utf8'}).stdout.trim()
  assert.equal(seen(), 'NO_CHANNELS')
  for (const folder of ['freetvbox', 'mighty']) {
    const config = path.join(root, folder, 'alpine/var/lib/tvheadend/channel/config')
    fs.mkdirSync(config, {recursive: true})
    assert.equal(seen(), 'NO_CHANNELS')
    fs.writeFileSync(path.join(config, 'abc'), '{}')
    assert.equal(seen(), 'HAS_CHANNELS')
    fs.rmSync(path.join(root, folder), {recursive: true})
  }
  fs.rmSync(root, {recursive: true})
})

test('channels that could not be checked are not taken for no channels', async () => {
  const found = async (output) => (await installSourcesOn({mac: null,
    shell: {run: async (command) => ({code: 0, output: command === channelsSeenCommand() ? output : ''})}})).hasChannels
  assert.deepEqual([await found('HAS_CHANNELS'), await found('NO_CHANNELS'), await found('')], [true, false, null])
})
