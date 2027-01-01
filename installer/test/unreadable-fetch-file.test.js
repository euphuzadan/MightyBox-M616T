import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {DatabaseSync} from 'node:sqlite'
import {restoreBackupFile} from '../src/backup-file.js'
import {bringAcross} from '../src/bring-across.js'
import {cameBackOf} from '../src/came-back.js'
import {readParentalStatus} from '../src/fetch-parental.js'
import {COPY_LIMITS} from '../src/fetch-copy-script.js'
import {COPY_MS, FULL_DISK, SNAPSHOT_DIR, UNWRITABLE_DRIVE, readFetchSources, snapshotFetchData, userEnvCommand,
  webSqlStateCommand} from '../src/fetch-sources.js'
import {readOrTell} from '../src/readable-files.js'
import {readFetchLibrary} from '../src/fetch-recordings.js'
import {CLEAR_FETCH_ADVICE, chosenSources, fullDriveAdvice, saveFetchCopy} from '../src/install.js'
import {installSourcesOn, laterSources} from '../src/install-choices.js'
import {currentFiles} from '../src/kept.js'
import {withoutUnread} from '../src/waiting-settings.js'
import {FETCH_UNREAD, SOME_UNREAD, nothingLeft, nothingToBring} from '../src/source-choice.js'
import {NETWORK_NAME} from '../src/tvheadend.js'
import {goodBackup} from './backup-fixtures.js'
import {treeHashes, write} from './uninstall-fixtures.js'

const roots = []
const isRoot = process.getuid?.() === 0
const DATABASE = 'tmp/sda1/chrome_config/fetch-user/databases/https_mw.fetchtv.com.au_0/1'
const DUMP = 'tmp/sda1/sql_backup_recordings.txt'
const ROW = 'INSERT INTO recordings(id,meta_data) VALUES ("1","{""diskId"":12,""name"":""Example Show""}");'

const makeBox = ({files, hasDownload = true}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'unreadable-fetch-'))
  roots.push(root)
  fs.mkdirSync(path.join(root, 'work/stubs'), {recursive: true})
  for (const [name, text] of Object.entries(files)) write(root, name, text)
  const own = (text) => text.replaceAll('/tmp/freetvbox-fetch-copy', `${root}/work/copy`)
    .replaceAll('/tmp/sda1', `${root}/tmp/sda1`).replaceAll('/root/', `${root}/root/`)
  const shell = {
    run: async (command) => {
      const {status, stdout} = spawnSync('sh', ['-c', own(command)], {encoding: 'utf8',
        env: {...process.env, PATH: `${root}/work/stubs:${process.env.PATH}`}})
      return {code: status, output: stdout.trim()}
    },
    upload: async ({data, path: file}) => fs.writeFileSync(own(file), own(data.toString())),
    ...(hasDownload && {download: async (file) => fs.readFileSync(own(file))}),
  }
  return {root, shell, lock: (name) => fs.chmodSync(path.join(root, name), 0),
    unlock: (name) => fs.chmodSync(path.join(root, name), 0o600),
    copyOf: (name) => path.join(root, SNAPSHOT_DIR, name),
    failFor: ({tool, file, how}) => fs.writeFileSync(path.join(root, 'work/stubs', tool),
      `#!/bin/sh\ncase "$1" in *${file}) ${how} ;; esac\nexec /bin/${tool} "$@"\n`, {mode: 0o755}),
    repair: (tool) => fs.rmSync(path.join(root, 'work/stubs', tool))}
}

const QUICK = {file: 5, reads: 30, writes: 30, pulse: 0}

const databaseBytes = () => {
  const file = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'fetch-db-')), 'db')
  roots.push(path.dirname(file))
  const database = new DatabaseSync(file)
  database.exec('CREATE TABLE recordings (meta_data TEXT)')
  database.prepare('INSERT INTO recordings VALUES (?)').run('{"diskId":7,"name":"From the database"}')
  database.close()
  return fs.readFileSync(file)
}

const FILES = {[DATABASE]: databaseBytes(), [DUMP]: ROW, 'tmp/sda1/dvb.txt': '[]',
  'root/user_env.txt': '{"time_zone":"600","pin":"1234"}'}

after(() => roots.forEach((root) => fs.rmSync(root, {recursive: true, force: true})))

test('a Fetch file that cannot be read is left out, named in the log, and never touched',
  {skip: isRoot}, async () => {
    const box = makeBox({files: FILES})
    box.lock(DATABASE)
    const notes = []
    const result = await snapshotFetchData({shell: box.shell, ui: {note: (text) => notes.push(text)}})
    assert.equal(result.saved, true)
    assert.deepEqual(result.notCopied, ['databases/https_mw.fetchtv.com.au_0/1'])
    assert.equal(notes.length, 1)
    assert.doesNotMatch(notes[0], /1234|Example/)
    assert.equal(fs.readFileSync(box.copyOf('sql_backup_recordings.txt'), 'utf8'), ROW)
    assert.equal(fs.readFileSync(box.copyOf('not-copied'), 'utf8'), 'databases/https_mw.fetchtv.com.au_0/1\n')
    assert.ok(fs.existsSync(box.copyOf('taken')))
    assert.ok(!fs.existsSync(box.copyOf('databases/https_mw.fetchtv.com.au_0/1')))
    box.unlock(DATABASE)
    assert.deepEqual(fs.readFileSync(path.join(box.root, DATABASE)), FILES[DATABASE])
  })

test('the telnet shell of the box takes no ! in these commands as a line from its history', async () => {
  const sent = []
  const shell = {run: async (command) => {
    sent.push(command)
    return {code: 0, output: ''}
  }}
  await readFetchLibrary({shell, sources: {recordings: [{}]}})
  await currentFiles({shell})
  await readParentalStatus({shell})
  assert.ok(sent.every((command) => command.length < 4000))
  for (const command of [...sent, userEnvCommand(), webSqlStateCommand('/a'), readOrTell(['/a', '/b'])]) {
    assert.doesNotMatch(command, /![^ =(]/)
  }
})

test('a copy with every file has no list, is private, and is never replaced', async () => {
  const box = makeBox({files: FILES})
  assert.deepEqual(await snapshotFetchData({shell: box.shell}),
    {saved: true, directory: SNAPSHOT_DIR, notCopied: []})
  assert.ok(!fs.existsSync(box.copyOf('not-copied')))
  assert.equal(fs.statSync(box.copyOf('user_env.txt')).mode & 0o077, 0)
  const before = treeHashes(path.join(box.root, SNAPSHOT_DIR))
  write(box.root, DUMP, 'newer')
  assert.equal((await snapshotFetchData({shell: box.shell})).saved, false)
  assert.deepEqual(treeHashes(path.join(box.root, SNAPSHOT_DIR)), before)
})

test('a cut file that an earlier stopped install left in the copy goes away', {skip: isRoot}, async () => {
  const box = makeBox({files: {...FILES,
    [`${SNAPSHOT_DIR.slice(1)}/databases/https_mw.fetchtv.com.au_0/1`]: 'half'}})
  box.lock(DATABASE)
  await snapshotFetchData({shell: box.shell})
  assert.ok(!fs.existsSync(box.copyOf('databases/https_mw.fetchtv.com.au_0/1')))
})

test('a file that an earlier run proved stays when its original cannot be read any more', {skip: isRoot}, async () => {
  const box = makeBox({files: FILES})
  box.failFor({tool: 'cat', file: '/databases/*/1', how: 'exec sleep 30'})
  const first = await snapshotFetchData({shell: box.shell, limits: QUICK})
  assert.deepEqual([first.isUnfinished, first.notCopied], [true, ['databases/https_mw.fetchtv.com.au_0/1']])
  box.repair('cat')
  box.lock(DUMP)
  assert.deepEqual(await snapshotFetchData({shell: box.shell}),
    {saved: true, directory: SNAPSHOT_DIR, notCopied: []})
  assert.equal(fs.readFileSync(box.copyOf('sql_backup_recordings.txt'), 'utf8'), ROW)
  assert.deepEqual(fs.readFileSync(box.copyOf('databases/https_mw.fetchtv.com.au_0/1')), FILES[DATABASE])
  assert.ok(!fs.existsSync(box.copyOf('not-copied')))
})

test('a folder that cannot be read leaves out only what is in it', {skip: isRoot}, async () => {
  const locked = 'tmp/sda1/chrome_config/fetch-user/databases/locked'
  const box = makeBox({files: {...FILES, [`${locked}/1`]: 'one', 'tmp/sda1/chrome_config/fetch-user/databases/z/1': 'two'}})
  box.lock(locked)
  const {saved, notCopied} = await snapshotFetchData({shell: box.shell})
  box.unlock(locked)
  fs.chmodSync(path.join(box.root, locked), 0o700)
  assert.deepEqual([saved, notCopied], [true, ['databases/locked']])
  assert.deepEqual(fs.readFileSync(box.copyOf('databases/https_mw.fetchtv.com.au_0/1')), FILES[DATABASE])
  assert.equal(fs.readFileSync(box.copyOf('databases/z/1'), 'utf8'), 'two')
})

test('a proven file stays when its folder cannot be read any more', {skip: isRoot}, async () => {
  const folder = path.dirname(DATABASE)
  const box = makeBox({files: FILES})
  await snapshotFetchData({shell: box.shell})
  fs.rmSync(box.copyOf('taken'))
  box.lock(folder)
  await snapshotFetchData({shell: box.shell})
  fs.chmodSync(path.join(box.root, folder), 0o700)
  assert.deepEqual(fs.readFileSync(box.copyOf('databases/https_mw.fetchtv.com.au_0/1')), FILES[DATABASE])
})

for (const [name, how] of [['takes too long', 'exec sleep 30'],
  ['gives a read error', 'echo "ls: taken: Input/output error" >&2; exit 1']]) {
  test(`a finished copy stays as it is when the look for it ${name}`, {skip: isRoot}, async () => {
    const box = makeBox({files: FILES})
    await snapshotFetchData({shell: box.shell})
    const before = treeHashes(path.join(box.root, SNAPSHOT_DIR))
    box.failFor({tool: 'ls', file: '/taken', how})
    box.lock(DATABASE)
    const result = await snapshotFetchData({shell: box.shell, limits: QUICK})
    assert.equal(result.isUnfinished, true)
    assert.deepEqual(treeHashes(path.join(box.root, SNAPSHOT_DIR)), before)
  })
}

test('nothing is touched when the list of proven files cannot be read', {skip: isRoot}, async () => {
  const box = makeBox({files: FILES})
  await snapshotFetchData({shell: box.shell})
  fs.rmSync(box.copyOf('taken'))
  box.lock(DATABASE)
  const before = treeHashes(path.join(box.root, SNAPSHOT_DIR))
  box.failFor({tool: 'cp', file: '/proven', how: 'echo "cp: proven: Input/output error" >&2; exit 1'})
  assert.equal((await snapshotFetchData({shell: box.shell})).isUnfinished, true)
  assert.deepEqual(treeHashes(path.join(box.root, SNAPSHOT_DIR)), before)
})

test('a drive that cannot be written to stops with what to do', {skip: isRoot}, async () => {
  const box = makeBox({files: FILES})
  fs.chmodSync(path.join(box.root, 'tmp/sda1'), 0o500)
  await assert.rejects(snapshotFetchData({shell: box.shell}),
    {message: UNWRITABLE_DRIVE[0], advice: UNWRITABLE_DRIVE[1]})
  fs.chmodSync(path.join(box.root, 'tmp/sda1'), 0o700)
  const full = {run: async () => ({code: 1, output: 'SNAPSHOT_FULL'}), upload: async () => {}}
  await assert.rejects(snapshotFetchData({shell: full}),
    {code: 'drive-full', message: FULL_DISK[0], advice: FULL_DISK[1]})
  const lost = {run: async () => ({code: 255, output: ''}), upload: async () => {}}
  await assert.rejects(snapshotFetchData({shell: lost}), /Could not save a copy/)
})

test('a full drive before the install uses the words of the space check', async () => {
  const shell = {upload: async () => {}, run: async (command) => ({code: 0, output: command.includes('run.sh') &&
    !command.includes('rm') ? 'SNAPSHOT_FULL' : command.includes('/dev/sda1 ]') ? 'present'
    : command.startsWith('grep') ? 'xfs' : command.startsWith('df') ? '/dev/sda1 1000000000 999000000 1048576 100% /tmp/sda1'
      : command.startsWith('ls') ? '40' : ''})}
  const stopOf = (installed) => saveFetchCopy({shell, ui: {}, facts: {installed, phoenix: null,
    environment: {MEMCONFIG: installed ? 'vmalloc=1 LD_PRELOAD=/root/freetvbox/hook.so' : 'vmalloc=1'}}})
  const message = 'The hard drive has only 1.0 GB free; at least 4 GB is needed.'
  await assert.rejects(stopOf(false), {message, advice: fullDriveAdvice()})
  await assert.rejects(stopOf(true), {message, advice: CLEAR_FETCH_ADVICE})
})

test('Bring in never says that nothing is left when the Fetch data cannot be read', () => {
  const sources = laterSources({sets: [], plan: {source: 'none', isUnread: true}})
  assert.equal(nothingLeft(sources), SOME_UNREAD)
  assert.match(nothingLeft(laterSources({sets: [], plan: {source: 'none'}})), /nothing left/)
})

test('the text dumps stand in for a database that cannot be read, with nothing to tell',
  {skip: isRoot}, async () => {
    const box = makeBox({files: FILES})
    assert.equal((await readFetchSources({shell: box.shell})).source, 'websql')
    box.lock(DATABASE)
    const sources = await readFetchSources({shell: box.shell})
    assert.deepEqual([sources.source, sources.isUnread, sources.recordings[0].name],
      ['dumps', false, 'Example Show'])
    assert.equal(sources.userEnv.time_zone, '600')
  })

test('the copy ends inside the time that the installer waits for it', () => {
  const {reads, writes, pulse} = COPY_LIMITS
  assert.ok((reads + writes + 2 * pulse) * 1000 + 60000 < COPY_MS)
})

const wordsBefore = async ({shell}) => {
  const said = []
  const say = (text) => said.push(text)
  await chosenSources({shell, facts: {mac: '00:00:00:00:00:00', installed: null}, options: {},
    ui: {step: (_, work) => work(), interactive: () => false, info: say, warn: say, title: say}})
  return said.filter((text) => text.includes('hard drive'))
}

test('with no dump to stand in, the person hears about it and the install can go on',
  {skip: isRoot}, async () => {
    for (const hasDownload of [true, false]) {
      const {[DUMP]: _, ...files} = FILES
      const box = makeBox({files, hasDownload})
      assert.equal((await readFetchSources({shell: box.shell})).isUnread, false)
      box.lock(DATABASE)
      const found = await installSourcesOn({shell: box.shell, mac: '00:00:00:00:00:00'})
      assert.deepEqual([found.fetch, found.isUnread, found.isFetchUnread], [null, false, true])
      assert.equal(nothingToBring(found), FETCH_UNREAD)
      assert.match(nothingToBring({...found, isUnread: true}), /safe on the hard drive/)
      assert.deepEqual(await wordsBefore(box), [FETCH_UNREAD])
    }
  })

test('a dump that cannot be read never mixes with the copy, and counts as unread without one',
  {skip: isRoot}, async () => {
    const {[DATABASE]: _, ...files} = FILES
    const box = makeBox({files: {...files, [`${SNAPSHOT_DIR.slice(1)}/sql_backup_recordings.txt`]: ROW}})
    box.lock(DUMP)
    const sources = await readFetchSources({shell: box.shell})
    assert.deepEqual([sources.recordings.length, sources.isUnread], [1, false])
    box.lock(`${SNAPSHOT_DIR.slice(1)}/sql_backup_recordings.txt`)
    assert.equal((await readFetchSources({shell: box.shell})).isUnread, true)
  })

test('an import that finds nothing readable says so and stays open for later', async () => {
  const commands = []
  const shell = {run: async (command) => {
    commands.push(command)
    return {code: 0, output: ''}
  }}
  const across = await bringAcross({shell, client: {}, mac: 'a', ui: {step: (_, work) => work()},
    chosen: {sources: {}, answers: {source: 'fetch', 'import-series': true}},
    readPlan: async () => ({source: 'none', isUnread: true})})
  assert.deepEqual(cameBackOf({across}).missing, [{text: SOME_UNREAD}])
  assert.ok(!commands.some((command) => command.includes('date >')))
})

test('an unreadable list of watch positions or pins stays, and the readable ones get the kept lines',
  {skip: isRoot}, async () => {
    const box = makeBox({files: {'tmp/sda1/freetvbox/progress.txt': 'new 10\n', 'tmp/sda1/freetvbox/pinned.txt': 'new\n',
      'tmp/sda1/freetvbox/favourites.txt': 'c\t7\t7 Sydney\n'}})
    box.lock('tmp/sda1/freetvbox/progress.txt')
    box.lock('tmp/sda1/freetvbox/favourites.txt')
    const current = await currentFiles({shell: withSettingCommand(box)})
    assert.deepEqual(current.unread, ['favourites.txt', 'progress.txt'])
    assert.equal(current['pinned.txt'], 'new')
    assert.deepEqual(withoutUnread({unread: current.unread, files: {'progress.txt': 'old', 'pinned.txt': 'old\nnew'}}),
      {'pinned.txt': 'old\nnew'})
  })

test('a list that ends early or a recording with no details says so at the end', async () => {
  const shellThat = (output) => ({run: async () => ({code: 0, output})})
  const sources = {recordings: [{diskId: 11, name: 'Example Show'}]}
  const cut = await readFetchLibrary({shell: shellThat('record1 11 5 read\nmore'), sources})
  assert.deepEqual([cut.recordings.length, cut.isCut], [1, true])
  const {recordings: [named, nameless], isCut} = await readFetchLibrary({sources,
    shell: shellThat('record1 11 5 read\nrecord2 02 5 unread')})
  assert.deepEqual([named.isNameless, nameless.isNameless, isCut], [undefined, true, false])
  const across = {answers: {source: 'fetch'}, sources: {fetch: {}, lastInstall: null}, kept: {lost: {}}, file: {},
    fetch: {done: {recordings: 2, nameless: ['Fetch recording record2']}, plan: {series: [], favourites: []}}}
  assert.deepEqual(cameBackOf({across}).missing.map(({text}) => text),
    ['Titles of these recordings, so the file name shows: Fetch recording record2.'])
})

test('a recording whose details cannot be read keeps its video and a number of its own',
  {skip: isRoot}, async () => {
    const files = Object.fromEntries([1, 2, 3].flatMap((number) =>
      [[`tmp/sda1/PVR/record${number}.mpg`, 'video'], [`tmp/sda1/PVR/record${number}.mda`, `1${number}`]]))
    const box = makeBox({files})
    box.lock('tmp/sda1/PVR/record2.mda')
    box.lock('tmp/sda1/PVR/record3.mda')
    const {recordings} = await readFetchLibrary({shell: box.shell,
      sources: {recordings: [{diskId: 11, name: 'Example Show'}]}})
    assert.deepEqual(recordings.map(({title, diskId, bytes}) => [title, diskId, bytes]),
      [['Example Show', '11', 5], ['Fetch recording record2', '02', 5], ['Fetch recording record3', '03', 5]])
  })

const SETTINGS = 'tmp/sda1/freetvbox/settings.conf'
const importUi = () => ({step: (_, work) => work(), warn: () => {}, info: () => {}, title: () => {}, table: () => {},
  line: () => {}, confirm: async () => true, note: () => {}})
const recorder = {call: async (name) => name.startsWith('channel/grid')
  ? {entries: [{uuid: 'c', number: 7, name: '7 Sydney', services: ['s'], enabled: true}], total: 1}
  : name.startsWith('mpegts/network/grid') ? {entries: [{uuid: 'n', networkname: NETWORK_NAME}]}
    : name.startsWith('mpegts/mux/grid')
      ? {entries: [{uuid: 'm', network_uuid: 'n', enabled: true, scan_result: 1, num_svc: 1, num_chn: 1}]}
      : {entries: [], total: 0}}
const FETCH_SETTINGS = {'tmp/sda1/sql_backup_data_store.txt': 'INSERT INTO data_store(name,value) VALUES ' +
  '("LOCAL_SETTINGS","{""CAPTIONS"":{""language"":""English""}}");'}

const importInto = async (box) => {
  const sources = {fetch: {hasSettings: true}, lastInstall: null, isInstalled: true, isLater: true}
  return bringAcross({shell: withSettingCommand(box), client: recorder, ui: importUi(), mac: 'a', isLater: true,
    chosen: {sources, answers: {source: 'fetch', 'import-settings': true}}})
}

const withSettingCommand = ({shell}) => ({...shell, run: (command) => shell.run(command.replace(
  /sh \/root\/freetvbox\/uninstall\.sh setting (\S+)/, '[ ! -f /tmp/sda1/freetvbox/$1 ] || cat /tmp/sda1/freetvbox/$1'))})

test('an import adds to the settings of the box, and never replaces settings that cannot be read',
  {skip: isRoot}, async () => {
    const readable = makeBox({files: {...FETCH_SETTINGS, [SETTINGS]: 'zoom=1\n'}})
    const added = await importInto(readable)
    assert.equal(added.fetch.done.settings, 1)
    assert.equal(fs.readFileSync(path.join(readable.root, SETTINGS), 'utf8'), 'zoom=1\nsubtitles=1\n')
    const box = makeBox({files: {...FETCH_SETTINGS, [SETTINGS]: 'zoom=1\n'}})
    box.lock(SETTINGS)
    const across = await importInto(box)
    assert.equal(across.fetch.done.settings, 0)
    assert.deepEqual(cameBackOf({across}).missing.map(({text}) => text), [SOME_UNREAD])
    box.unlock(SETTINGS)
    assert.equal(fs.readFileSync(path.join(box.root, SETTINGS), 'utf8'), 'zoom=1\n')
  })

test('kept settings and a backup file never replace settings that cannot be read', {skip: isRoot}, async () => {
  const box = makeBox({files: {[SETTINGS]: 'zoom=1\n'}})
  box.lock(SETTINGS)
  const asked = []
  const sources = {fetch: null, lastInstall: {id: '1', recordings: 2, hasSettings: true,
    sets: [{id: '1', recordings: 2, hasSettings: true}]}}
  const across = await bringAcross({shell: box.shell, client: recorder, ui: importUi(), mac: 'a',
    chosen: {sources, answers: {source: 'last-install', 'restore-recordings': true}},
    restoreKept: async ({wanted}) => {
      asked.push(wanted)
      return {brought: true, recordings: 2, missing: {}}
    }})
  assert.equal(across.isUnread, true)
  assert.deepEqual(asked, [{recordings: true, settings: false}])
  assert.equal(across.kept.lost.settings, true)
  await restoreBackupFile({shell: withSettingCommand(box), client: recorder, ui: importUi(),
    chosen: {name: 'a.json', backup: goodBackup()}})
  const staged = path.join(box.root, 'tmp/sda1/freetvbox/.kept-restore')
  assert.ok(fs.existsSync(path.join(staged, 'remote-keys.txt')))
  assert.ok(!fs.existsSync(path.join(staged, 'settings.conf')))
})
