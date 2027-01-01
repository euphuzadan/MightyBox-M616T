import {test} from 'node:test'
import assert from 'node:assert/strict'
import {bringAcross} from '../src/bring-across.js'
import {cameBackOf} from '../src/came-back.js'
import {seriesPlan} from '../src/fetch-series.js'
import {context, seriesTag} from './fetch-fixtures.js'

const channel = {uuid: 'c-seven', number: 7, name: '7 Sydney'}
const fetchPlan = () => ({source: 'websql', relink: [], recordings: [],
  series: seriesPlan({seriesTags: [seriesTag(), seriesTag({id: '2', channelName: '7 Sydney',
    channelNumber: 7}), seriesTag({id: '3', name: 'Lost Show', channelName: 'Nowhere TV',
    channelNumber: 999})], rules: [{uuid: 'kept', name: 'Example Show', channel: 'c-ten-hd'}],
  context: context()}),
  favourites: [{position: 0, fetchId: '1', channel, candidates: [channel, channel], needsChoice: true},
    {position: 1, fetchId: '2', channel: null}],
  existingFavourites: ['old'], currentSettings: '',
  settings: [{key: 'subtitles', value: 1, action: 'add'}],
  parental: {action: 'import', level: 40, limit: 'pg'}})

const SOURCES = {lastInstall: {recordings: 12, hasSettings: true,
  isOnComputer: false, sets: [{id: '1', recordings: 12, hasSettings: true}]},
  fetch: {recordings: 3, series: 3, favourites: 2, hasSettings: true, hasParentalLock: true}}
const FETCH_ALL = {source: 'fetch', 'import-series': true, 'import-favourites': true,
  'import-settings': true, 'import-parental': true}
const FETCH_CHANGES = ['dvr/autorec/create', 'favourites.txt', 'settings.conf', 'parental']

const bring = async ({answers, sources = SOURCES, isDone = false, plan = fetchPlan()}) => {
  const did = []
  const said = []
  const say = (text) => said.push(text)
  const refuse = () => assert.fail('a question came after the choice')
  const ui = {title: say, info: say, warn: say, line: say, table: (rows) => rows.forEach(([key]) => say(key)),
    step: async (label, action) => action(), confirm: refuse, ask: refuse,
    choose: async (_question, _options, picked, {isSettled}) => (isSettled ? picked : refuse())}
  const shell = {run: async (command) => {
    if (/date > .*fetch-import\.done/.test(command)) did.push('import done')
    if (/record1\.mpg/.test(command)) did.push('moved')
    if (/settings-lock; echo/.test(command)) did.push('parental')
    return {code: 0, output: isDone && /fetch-import\.done/.test(command) ? 'DONE' : ''}
  }, upload: async ({path}) => { did.push(path.split('/').pop()) }}
  const client = {call: async (path) => {
    if (path.startsWith('dvr/entry/grid')) return {entries: []}
    did.push(path)
    return {}
  }}
  const across = await bringAcross({shell, client, ui, mac: 'm',
    chosen: answers && {answers, sources, backup: {name: 'a.json'}}, readPlan: async () => plan,
    restoreKept: async ({wanted}) => {
      did.push(...Object.keys(wanted).filter((part) => wanted[part]).map((part) => `kept ${part}`))
      return {brought: true, settings: wanted.settings, recordings: 12, favourites: 5, rules: 4}
    },
    restoreFile: async ({chosen}) => {
      did.push(chosen.name)
      return {brought: true, favourites: 2, rules: 1}
    }})
  return {across, did, said: said.join('\n')}
}

test('each source is the only one that changes settings', async () => {
  const did = async (answers) => (await bring({answers})).did
  const everyTick = {...FETCH_ALL, 'restore-recordings': true}
  assert.deepEqual(await did({...everyTick, source: 'last-install'}), ['kept recordings', 'kept settings', 'import done'])
  assert.deepEqual(await did({...FETCH_ALL, source: 'file'}), ['a.json', 'import done'])
  assert.deepEqual(await did({...FETCH_ALL, source: 'fresh'}), ['import done'])
  assert.deepEqual(await did(FETCH_ALL), [...FETCH_CHANGES, 'import done'])
})

test('each Fetch tick acts alone', async () => {
  const keys = ['import-series', 'import-favourites', 'import-settings', 'import-parental']
  for (const [index, key] of keys.entries()) {
    const {did} = await bring({answers: {source: 'fetch', [key]: true}})
    assert.deepEqual(did, [FETCH_CHANGES[index], 'import done'], key)
  }
})

test('the Fetch recordings come with any source, and only when they are ticked', async () => {
  for (const source of ['last-install', 'file', 'fresh', 'fetch']) {
    for (const isTicked of [true, false]) {
      const plan = {...fetchPlan(), recordings: [{record: 'record1', diskId: '1', fileName: 'Show.ts'}]}
      const {across, did} = await bring({plan,
        answers: {source, 'restore-recordings': true, 'import-recordings': isTicked}})
      assert.equal(did.includes('moved'), isTicked, `${source} ${isTicked}`)
      assert.equal(cameBackOf({across, channels: 1}).missing.some(({text}) =>
        text === '1 Fetch recording, still on the hard drive.'), isTicked)
    }
  }
})

test('the recordings and the settings of the last install come back apart', async () => {
  const did = async (answers) => (await bring({answers})).did
  assert.deepEqual(await did({source: 'fresh', 'restore-recordings': true}),
    ['kept recordings', 'import done'])
  assert.deepEqual(await did({source: 'last-install', 'restore-recordings': false}),
    ['kept settings', 'import done'])
})

test('recordings come from every kept set, and settings only from the newest', async () => {
  const calls = []
  const sets = [{id: '3', recordings: 0, hasSettings: false}, {id: '2', recordings: 4, hasSettings: true},
    {id: '1', recordings: 3, hasSettings: false}]
  const across = await bringAcross({shell: {run: async () => ({code: 0, output: ''})}, client: {},
    ui: {}, chosen: {answers: {source: 'last-install', 'restore-recordings': true},
      sources: {lastInstall: {recordings: 7, hasSettings: true, sets}}},
    restoreKept: async ({id, wanted}) => {
      calls.push([id, wanted.recordings, wanted.settings])
      return id === '1' ? {brought: false, failed: true}
        : {brought: true, recordings: 4, favourites: 5, rules: 1, missing: {series: ['A']}}
    }})
  assert.deepEqual(calls, [['2', true, true], ['1', true, false]])
  const {cameBack, missing} = cameBackOf({across})
  assert.deepEqual(cameBack, ['4 Freetvbox recordings.', 'Settings, 5 favourite channels and 1 series recording.'])
  assert.deepEqual(missing.map(({text}) => text),
    ['3 Freetvbox recordings, still on the hard drive.', 'Series recordings: A.'])
})

test('the first bring-in is not done while something from the last install did not come back', async () => {
  const marks = async (result) => {
    const ran = []
    const shell = {run: async (command) => {
      ran.push(command)
      return {code: 0, output: ''}
    }}
    await bringAcross({shell, client: {}, ui: {}, restoreKept: async () => result,
      chosen: {answers: {source: 'last-install'}, sources: SOURCES}})
    return ran.some((command) => /date > .*fetch-import\.done/.test(command))
  }
  assert.equal(await marks({brought: false, failed: true}), false)
  assert.equal(await marks({brought: true}), true)
})

test('settings from a file or from Fetch count as back at once, also when kept recordings did not come', async () => {
  const marks = async (source, isBrought = true) => {
    const ran = []
    const shell = {upload: async () => {}, run: async (command) => {
      ran.push(command)
      return {code: 0, output: ''}
    }}
    const say = () => {}
    await bringAcross({shell, client: {call: async () => ({entries: []})},
      ui: {title: say, info: say, warn: say, line: say, table: say, step: async (label, action) => action()},
      restoreKept: async () => ({brought: false, failed: true}),
      restoreFile: async () => ({brought: isBrought, failed: !isBrought}), readPlan: async () => ({...fetchPlan(), favourites: []}),
      chosen: {answers: {source, 'restore-recordings': true, 'import-settings': true}, sources: SOURCES}})
    assert.ok(!ran.some((command) => /date > .*fetch-import/.test(command)))
    return ran.some((command) => command.includes(`echo ${source} >>`) && command.includes('kept-restored'))
  }
  assert.equal(await marks('file'), true)
  assert.equal(await marks('fetch'), true)
  assert.equal(await marks('file', false), false)
})

test('an update brings nothing, and a later install never imports from Fetch twice', async () => {
  const update = await bring({answers: null})
  assert.deepEqual([update.across, update.did], [null, []])
  assert.deepEqual((await bring({answers: FETCH_ALL, isDone: true})).did, [])
})

test('what Fetch could not give is named on the end page', async () => {
  const {across} = await bring({answers: {...FETCH_ALL, 'restore-recordings': false}})
  const view = cameBackOf({across, channels: 34})
  assert.deepEqual(view.missing.map(({text}) => text), [
    'The series recording “Lost Show”, because its channel wasn’t found.',
    '1 favourite channel, because it wasn’t found.',
    'The parental lock. Set it again on the TV: Settings › System › Parental controls.'])
  assert.deepEqual(view.onDrive, ['12 Freetvbox recordings.',
    'Your settings from your last install. Freetvbox isn’t using them.'])
  assert.equal(view.setAgain[0].title, 'Parental lock and Settings PIN')
})
