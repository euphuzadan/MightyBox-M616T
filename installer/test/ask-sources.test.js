import {test} from 'node:test'
import assert from 'node:assert/strict'
import {askSources, readBackupOption, typedPath} from '../src/ask-sources.js'
import {answersFor, answersOf, choicesOfLastTime, firstSource, sourceNote, sourceRows} from '../src/source-choice.js'
import {TV_CHOICES} from '../src/tv-choice.js'
import {renderedWords} from './source-words.js'

const lastInstall = {recordings: 12, savedOn: '21 December 2026, 9:40 pm', savedAt: 200e3,
  isOnComputer: false, hasSettings: true, isRest: false}
const fetch = {recordings: 32, series: 14, favourites: 19, hasSettings: true, hasParentalLock: true}
const none = {lastInstall: null, fetch: null, file: null}
const all = {...none, lastInstall, fetch}
const backup = {name: 'a.json', backup: {saved_at: 100}}

const isTvQuestion = (options) => options[0].startsWith(TV_CHOICES[0].title)

const terminal = ({yes = false, no = [], picks = [], typed = [], tv = 0} = {}) => {
  const asked = []
  const said = []
  const tvAsked = []
  const say = (text) => said.push(text)
  return {asked, said, tvAsked, title: say, info: say, warn: say, interactive: () => !yes,
    confirm: async (question, key, {isYes}) => {
      asked.push(question)
      return isYes && !no.includes(key)
    },
    choose: async (_question, options, first) => {
      if (isTvQuestion(options)) {
        tvAsked.push(options)
        return tv
      }
      asked.push(options)
      return yes || !picks.length ? first : picks.shift()
    },
    ask: async (question) => {
      asked.push(question)
      return typed.shift() ?? ''
    }}
}

test('--yes takes the last install when there is one, else Fetch, with all recordings', async () => {
  const chosen = async (sources) => (await askSources({ui: terminal({yes: true}), sources})).answers
  assert.deepEqual(await chosen(all),
    {source: 'last-install', 'restore-recordings': true, 'import-recordings': true})
  assert.deepEqual(await chosen({...all, lastInstall: null}), {source: 'fetch',
    'import-recordings': true, 'import-series': true, 'import-favourites': true,
    'import-settings': true, 'import-parental': true})
  assert.deepEqual(await chosen(none), {source: 'fresh'})
})

test('a box whose first bring-in is done keeps its settings, also with --yes', async () => {
  const sources = {...all, isInstalled: true}
  const chosen = async (more, yes) =>
    (await askSources({ui: terminal({yes}), sources: {...sources, ...more}})).answers.source
  for (const yes of [true, false]) {
    assert.equal(await chosen({isSettled: true}, yes), 'fresh')
    assert.equal(await chosen({}, yes), 'last-install')
  }
  assert.equal(firstSource({...sources, isInstalled: false, isSettled: true}), 'last-install')
})

test('each earlier install with settings is one more source, and the page and the terminal agree', async () => {
  const earlier = [{id: '20261102091500', savedOn: '2 November 2026, 8:15 pm', isOnComputer: false,
    isRest: false, hasSettings: true}]
  const sources = {...all, lastInstall: {...lastInstall, earlier}}
  const ui = terminal({picks: [1]})
  const {answers} = await askSources({ui, sources})
  assert.equal(answers.source, 'earlier-20261102091500')
  assert.deepEqual(answersOf(answers), answers)
  assert.deepEqual(sourceRows(sources).map(({title}) => title),
    ['Your last install', 'An earlier install', 'A backup file', 'Start fresh', 'Fetch'])
  assert.ok(renderedWords({sources}).includes('as they were on 2 November 2026, 8:15 pm.'))
  assert.match(ui.said.at(-1), /set it again on the TV/)
})

test('--backup chooses the file, and only the recordings are asked', async () => {
  for (const yes of [true, false]) {
    const ui = terminal({yes, no: yes ? [] : ['import-recordings']})
    const result = await askSources({ui, sources: all, backup})
    assert.deepEqual(result.answers, {source: 'file', 'restore-recordings': true,
      'import-recordings': yes})
    assert.equal(result.backup, backup)
    assert.deepEqual(ui.asked, ['12 Freetvbox recordings?', '32 Fetch recordings?'])
    assert.match(ui.said.join('\n'), /Changes you made after .* aren’t in this file\./)
  }
})

test('the questions stand in the order of the page: recordings, source, then the Fetch settings', async () => {
  const ui = terminal({picks: [3], no: ['import-parental']})
  const {answers} = await askSources({ui, sources: all})
  assert.deepEqual(ui.asked.map((question) => Array.isArray(question)
    ? question.map((option) => option.split('.')[0]) : question), ['12 Freetvbox recordings?',
    '32 Fetch recordings?', ['Your last install', 'A backup file', 'Start fresh', 'Fetch'],
    '14 series recordings?', '19 favourite channels?', 'Subtitle and picture settings?',
    'Parental lock?'])
  assert.equal(answers.source, 'fetch')
  assert.equal(answers['import-parental'], false)
  assert.match(ui.said.at(-1), /set it again on the TV/)
})

test('later, the settings on the box stay unless another source is chosen', async () => {
  const sources = {...all, isLater: true, isInstalled: true, fetch: {...fetch, ownFavourites: 5}}
  assert.deepEqual((await askSources({ui: terminal({yes: true}), sources})).answers,
    {source: 'fresh', 'restore-recordings': true, 'import-recordings': true})
  const ui = terminal()
  await askSources({ui, sources: {...sources, lastInstall: null, fetch: {recordings: 2}}})
  assert.deepEqual(ui.asked, ['2 Fetch recordings?'])
})

test('a wrong path for the backup file asks for the source again', async () => {
  const ui = terminal({picks: [1, 1, 1], typed: ['wrong.json', '', '"/tmp/a b.json"']})
  const paths = []
  const result = await askSources({ui, sources: all, readFile: async (file) => {
    paths.push(file)
    if (file === 'wrong.json') throw Object.assign(new Error('no'), {code: 'ENOENT'})
    return backup
  }})
  assert.deepEqual(paths, ['wrong.json', '/tmp/a b.json'])
  assert.equal(result.answers.source, 'file')
  assert.equal(result.backup, backup)
  assert.ok(ui.said.includes('There’s no file at that path.'))
})

test('a first install takes a typed backup file in place of the Fetch settings', async () => {
  const ui = terminal({typed: ['a.json']})
  const result = await askSources({ui, sources: {...none, fetch}, readFile: async () => backup})
  assert.deepEqual(result.answers, {source: 'file', 'import-recordings': true})
})

test('a path dragged into the terminal loses its quotes and backslashes', () => {
  const mac = {home: '/Users/sam', platform: 'darwin'}
  assert.equal(typedPath('/tmp/my\\ file.json ', mac), '/tmp/my file.json')
  assert.equal(typedPath('~/a.json', mac), '/Users/sam/a.json')
  assert.equal(typedPath('C:\\Temp\\a.json', {platform: 'win32'}), 'C:\\Temp\\a.json')
})

test('the terminal and the page have the same rows in the same words', async () => {
  const ui = terminal()
  await askSources({ui, sources: all})
  const page = renderedWords({sources: all})
  for (const {title, detail} of sourceRows(all)) {
    assert.ok(page.includes(title) && page.includes(detail), title)
    assert.ok(ui.asked.at(-1).includes(`${title}. ${detail}`), title)
  }
})

test('settings kept only on this computer say so, also when they are not used', () => {
  const sources = {...all, lastInstall: {...lastInstall, recordings: 0, isOnComputer: true}}
  assert.match(sourceRows(sources)[0].detail, /They’re on this computer\.$/)
  assert.equal(sourceNote({sources, source: 'fresh'}).lines[0], 'Your old Fetch settings stay on ' +
    'the hard drive, and your old Freetvbox settings stay on this computer, but Freetvbox won’t use them.')
  assert.deepEqual(answersFor({sources, source: 'last-install'}),
    {source: 'last-install', 'import-recordings': true})
})

test('a box with Freetvbox on it keeps its settings in place of a fresh start', () => {
  const titles = sourceRows({...all, isInstalled: true}).map(({title}) => title)
  assert.ok(titles.includes('The settings on the box') && !titles.includes('Start fresh'))
})

test('answers from outside pass only with a known source, and Fetch ticks only with Fetch', () => {
  assert.equal(answersOf({source: 'x'}), null)
  assert.equal(answersOf(undefined), null)
  assert.deepEqual(answersOf({source: 'file', 'import-series': true, 'import-recordings': 'yes'}),
    {source: 'file'})
  assert.equal(firstSource({...none, fetch: {recordings: 3}}), 'fresh')
})

test('the choices of last time come back, with every no', () => {
  const first = {lastInstall: null, fetch: {recordings: 32, series: 14, favourites: 0}, file: null}
  const sources = {...first, lastInstall: {recordings: 0, hasSettings: false}}
  const last = (answers, found = sources) =>
    choicesOfLastTime({sources: found, unfinished: {action: 'install', answers}})
  assert.equal(last({source: 'fresh'}, first).source, null)
  assert.deepEqual(last({source: 'fresh', 'import-recordings': false}),
    {source: 'fresh', ticks: {'import-recordings': false}})
  assert.equal(last({source: 'last-install'}).source, null)
  assert.equal(last({source: 'file'}).source, null)
  assert.deepEqual(choicesOfLastTime({sources, unfinished: null}), {source: null, ticks: {}})
})

test('without TV channels, nothing else is asked, and what waits is said and kept', async () => {
  const ui = terminal({tv: 1})
  const chosen = await askSources({ui, sources: {...none, fetch, hasChannels: false}})
  assert.deepEqual([chosen.withoutTv, ui.tvAsked.length, ui.asked], [true, 1, []])
  assert.deepEqual([chosen.answers.source, chosen.answers['import-recordings']], ['fetch', true])
  const said = ui.said.join(' ')
  assert.match(said, /Your Fetch recordings and settings stay on the hard drive\. When you connect an aerial/)
  assert.match(said, /freetvbox bring-in <address>/)
  const file = await askSources({ui: terminal(), sources: {...none, fetch}, backup, withoutTv: true})
  assert.deepEqual([file.withoutTv, file.answers.source, file.backup], [true, 'file', backup])
})

test('a box with nothing to bring in has no words about it', async () => {
  const ui = terminal({tv: 1})
  await askSources({ui, sources: none})
  assert.doesNotMatch(ui.said.join(' '), /stay|bring-in/)
})

test('without TV channels, Fetch data that cannot be read still waits on the hard drive', async () => {
  const ui = terminal({tv: 1})
  await askSources({ui, sources: {...none, isFetchUnread: true}})
  assert.match(ui.said.join(' '), /Your Fetch recordings and settings stay on the hard drive\. .*bring-in/)
})

test('--without-tv needs no answer, and --yes alone still finds channels', async () => {
  const flagged = terminal()
  assert.equal((await askSources({ui: flagged, sources: none, withoutTv: true})).withoutTv, true)
  const yes = terminal({yes: true, tv: 1})
  assert.equal((await askSources({ui: yes, sources: none})).withoutTv, undefined)
  assert.deepEqual([flagged.tvAsked, yes.tvAsked], [[], []])
})

test('the question about TV is never there for a box that has channels, nor for a later bring-in', async () => {
  for (const more of [{hasChannels: true}, {isInstalled: true}, {isLater: true, isInstalled: true}]) {
    for (const withoutTv of [false, true]) {
      const ui = terminal({tv: 1})
      const chosen = await askSources({ui, sources: {...all, ...more}, withoutTv})
      assert.deepEqual([ui.tvAsked, chosen.withoutTv], [[], undefined])
    }
  }
  const stopped = terminal({tv: 1})
  assert.equal((await askSources({ui: stopped, sources: {...all, isInstalled: true, hasChannels: false}})).withoutTv, true)
})

const lastTime = (answers, more = {}) => ({last: {action: 'install', answers, backupFile: null, withoutTv: false, ...more}})

test('the choices of an install that stopped are the first answers of the next one', async () => {
  const ui = terminal({typed: []})
  const answers = {source: 'fetch', 'restore-recordings': false, 'import-recordings': true, 'import-series': false}
  const chosen = await askSources({ui, sources: all, ...lastTime(answers)})
  assert.deepEqual([chosen.answers.source, chosen.answers['restore-recordings'], chosen.answers['import-series'],
    chosen.answers['import-favourites']], ['fetch', false, false, true])
  assert.match(ui.said[0], /^The last install didn’t finish\. .*press Enter to keep your choice from last time\.$/)
})

test('no TV from last time is the first answer, and an answer that no longer fits is dropped', async () => {
  const ui = terminal()
  const firsts = []
  const {choose} = ui
  ui.choose = async (question, options, first) => {
    firsts.push(first)
    return isTvQuestion(options) ? first : choose(question, options, first)
  }
  const again = await askSources({ui, sources: all, ...lastTime({source: 'fresh'}, {withoutTv: true})})
  assert.deepEqual([firsts, again.withoutTv, again.answers.source], [[1], true, 'fresh'])
  const gone = await askSources({ui: terminal(), sources: {...all, lastInstall: null},
    ...lastTime({source: 'last-install'})})
  assert.equal(gone.answers.source, 'fetch')
})

test('the backup file from last time is offered again, or named when it is gone', async () => {
  const last = lastTime({source: 'file'}, {backupFile: '/saved/a.json'})
  const ui = terminal()
  const chosen = await askSources({ui, sources: all, ...last, readFile: async () => ({...backup, file: '/saved/a.json'})})
  assert.deepEqual([chosen.answers.source, chosen.backup.file], ['file', '/saved/a.json'])
  assert.ok(ui.asked.includes('Press Enter to use a.json, or type the path of another backup file: '))
  const missing = terminal()
  const without = await askSources({ui: missing, sources: all, ...last,
    readFile: async () => { throw Object.assign(new Error('x'), {code: 'ENOENT'}) }})
  assert.deepEqual([without.answers.source, without.backup], ['last-install', null])
  assert.ok(missing.said.includes('The backup file from last time can’t be read: /saved/a.json'))
})

test('Enter keeps the settings on the box once they came back, with an older set or the old file still there', async () => {
  const settled = {...all, isInstalled: true, isSettled: true, hasChannels: false}
  const file = {readFile: async () => ({...backup, file: '/saved/a.json'})}
  for (const [answers, more] of [[{source: 'last-install'}, {}], [{source: 'fetch'}, {}],
    [{source: 'file'}, {backupFile: '/saved/a.json'}]]) {
    const ui = terminal()
    const chosen = await askSources({ui, sources: settled, ...file,
      ...lastTime({...answers, 'restore-recordings': false}, more)})
    assert.deepEqual([chosen.answers.source, chosen.backup, chosen.answers['restore-recordings']],
      ['fresh', null, false], answers.source)
    assert.doesNotMatch(ui.said.join(' '), /press Enter to keep/)
    const noTv = await askSources({ui: terminal({tv: 1}), sources: settled, ...file, ...lastTime(answers, more)})
    assert.deepEqual([noTv.withoutTv, noTv.answers.source], [true, 'fresh'], answers.source)
  }
  const earlier = await askSources({ui: terminal(), sources: {...all, isInstalled: true}, ...lastTime({source: 'last-install'})})
  assert.equal(earlier.answers.source, 'last-install')
})

test('a choice whose settings did not come back yet stays the first answer, also on a box with settings', async () => {
  const settled = {...all, lastInstall: {...lastInstall, id: '2'}, isInstalled: true, isSettled: true, hasChannels: false}
  const file = {readFile: async () => ({...backup, file: '/saved/a.json'})}
  const again = async ({sources = settled, answers, ...more}) => {
    const ui = terminal()
    const chosen = await askSources({ui, sources, ...file, ...lastTime(answers, more)})
    return [chosen.answers.source, ui.said.some((line) => /press Enter to keep/.test(line))]
  }
  const last = {source: 'last-install'}
  assert.deepEqual(await again({answers: last, settingsCame: false, installId: '2'}), ['last-install', true])
  assert.deepEqual(await again({answers: {source: 'file'}, settingsCame: false, backupFile: '/saved/a.json'}), ['file', true])
  for (const isSettled of [true, false]) {
    assert.deepEqual(await again({sources: {...settled, isSettled}, answers: {source: 'file'}, settingsCame: true,
      backupFile: '/saved/a.json'}), ['fresh', false])
  }
  const newer = {...settled, lastInstall: {...lastInstall, id: '3', earlier: [{...lastInstall, id: '2'}]}}
  assert.deepEqual(await again({sources: newer, answers: last, settingsCame: false, installId: '2'}), ['earlier-2', true])
  assert.deepEqual(await again({sources: {...settled, lastInstall: {...lastInstall, id: '1'}}, answers: last,
    settingsCame: false, installId: '2'}), ['fresh', false])
})

test('"press Enter to keep your choice" shows only when Enter keeps it', async () => {
  const said = async (more) => {
    const ui = terminal()
    await askSources({ui, sources: all, ...lastTime({source: 'last-install'}), ...more})
    return ui.said.some((line) => line.includes('press Enter to keep'))
  }
  assert.equal(await said({}), true)
  assert.equal(await said({withoutTv: true}), false)
  assert.equal(await said({backup}), false)
  assert.equal(await said({sources: {...all, lastInstall: null}}), false)
  assert.equal(await said({...lastTime({source: 'fetch'}), sources: {...none, fetch}}), true)
})

test('a wrong --backup path stops in plain words, on each system', async () => {
  const stop = (code, more) => readBackupOption({file: '/x.json', ...more,
    readFile: async () => { throw Object.assign(new Error(`${code}: open '/x.json'`), {code}) }})
    .then(assert.fail, ({message, advice}) => `${message} ${advice}`)
  assert.equal(await stop('ENOENT'),
    'There’s no file at that path. Nothing was changed. Check the path after --backup.')
  assert.match(await stop('EACCES'), /^The file at that path can’t be read\./)
  const read = (file, platform) => readBackupOption({file, platform, home: '/home/x', readFile: async (at) => at})
  assert.equal(await read('~/a.json', 'linux'), '/home/x/a.json')
  assert.equal(await read('~\\a.json', 'win32'), '/home/x/a.json')
  assert.equal(await read('~\\a.json', 'darwin'), '~\\a.json')
})
