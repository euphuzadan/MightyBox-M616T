import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import crypto from 'node:crypto'
import {spawnSync} from 'node:child_process'
import {makeBox, requestOk, boot, assertUninstalled, treeHashes, at, read, write, SCRIPT, dvrEntry,
  hostShell, reinstall, MINE_TITLE, FUTURE_START, DLNA_NAME, STOPPED, BOOT_SCRIPT, INSTALLED, STOCK,
  TVHEADEND} from './uninstall-fixtures.js'
import {importPlan} from '../src/fetch-recordings.js'
import {channelIndex} from '../src/fetch-channels.js'
import {readFavourites, writeFavourites} from '../src/fetch-favourites.js'
import {readSettings, writeSettings} from '../src/fetch-settings.js'
import {goodBackup} from './backup-fixtures.js'
import {missingItems, missingLines} from '../src/not-restored.js'
import {cameBackOf} from '../src/came-back.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-home-'))
const {findKeptSets, bringBack, saveComputerCopy, computerCopies, restoreKeptSet,
  tidyComputerCopies, listKeptSets, deleteKeptSets, parseKeptList, PART_WAY_WARNING} = await import('../src/kept.js')

const {bringAcross} = await import('../src/bring-across.js')
const {readBoxSetting} = await import('../src/waiting-settings.js')
const {installSourcesOn, laterSources} = await import('../src/install-choices.js')
const {answersFor, firstSource} = await import('../src/source-choice.js')

const MAC = '0c:56:5c:00:00:01'
const NOW = 1766000000
const SCRIPT_COMMANDS = ['bring-back', 'bring-back-games', 'entries-done', 'forget', 'restore-settings']

test('export, uninstall level a, reinstall and bring back leaves everything in place', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const sets = await findKeptSets({shell, mac: MAC})
  assert.equal(sets.length, 1)
  assert.equal(sets[0].recordings, 1)
  assert.equal(sets[0].onComputer, true)
  const result = await bringBack({shell, client: tvheadend.client, mac: MAC, set: sets[0], now: NOW})
  const data = 'tmp/sda1/freetvbox'
  assert.equal(read(box, `${data}/settings.conf`), 'clock=24\nvolume=5\n')
  assert.ok(fs.existsSync(at(box, `${data}/.kept-restore/ready`)))
  nextStart(box)
  assert.equal(result.recordings, 1)
  assert.equal(result.rules, 1)
  assert.equal(result.favourites, 2)
  assert.equal(read(box, `${data}/alpine/recordings/Mine.ts`), 'freetvbox video')
  assert.equal(read(box, `${data}/games/saves/blocks.sav`), 'save')
  assert.equal(read(box, `${data}/games/files/Added Game.gb`), 'rom')
  assert.equal(read(box, `${data}/games/scores.txt`), 'blocks=1200\n')
  const mine = tvheadend.state.entries.find((entry) => entry.filename === '/recordings/Mine.ts')
  assert.equal(mine.title.eng, MINE_TITLE)
  assert.equal(mine.channel, 'new-nine')
  const future = tvheadend.state.entries.find((entry) => entry.title.eng === 'Future show')
  assert.equal(future.start, FUTURE_START)
  assert.ok(!tvheadend.state.entries.some((entry) => entry.filename?.includes('/Imported/')))
  assert.deepEqual(tvheadend.state.rules.map((rule) => [rule.name, rule.channel, rule.config_name]),
    [['Gogglebox', 'new-ten', 'new-config']])
  const rule = tvheadend.state.rules[0].uuid
  assert.equal(read(box, `${data}/settings.conf`), 'clock=12\nvolume=5\nsubtitles=1\n')
  assert.equal(read(box, `${data}/favourites.txt`), 'new-ten\t10\t10 HD\nnew-nine\t9\t9HD Sydney\n')
  assert.equal(read(box, `${data}/reminders.txt`), [FUTURE_START, FUTURE_START + 1800, 9, 501,
    'new-nine', '9HD Sydney', 'Future news'].join('\t') + '\n')
  assert.equal(read(box, `${data}/recording-priority.txt`), `one-offs\n${rule}\n`)
  assert.equal(read(box, `${data}/progress.txt`), `${mine.uuid}\t60000\t0\n`)
  assert.equal(read(box, `${data}/deleted.txt`),
    `${mine.uuid}\t1700000000\t1\tkept\t/recordings/mine.ts\n`)
  assert.equal(read(box, `${data}/pinned.txt`), `recording:${mine.uuid}\nseries:Gogglebox\n`)
  assert.equal(read(box, `${data}/remote-keys.txt`), 'up\t0000c200\ndown\t0000c400\n')
  assert.equal(read(box, `${data}/stopped-episodes.txt`), `old-entry new-nine ${FUTURE_START} nine.com.au/G_9\n`)
  assert.equal(read(box, `${data}/recorded-episodes.txt`),
    '1700000000 abc.net.au/HQ_1\n1700600000 nine.com.au/G_8\n')
  assert.equal(read(box, `${data}/dlna-name`), DLNA_NAME)
  assert.ok(fs.existsSync(at(box, `${data}/dlna-disabled`)))
  assert.equal(fs.existsSync(at(box, `${data}/.kept-restore`)), false)
  assert.equal(fs.existsSync(at(box, 'tmp/sda1/freetvbox-kept')), false)
  assert.deepEqual(await computerCopies(MAC), [])
  assert.match(result.notes.join('\n'), /Pair phones and computers with the web app again/)
  assert.match(result.notes.join('\n'), /sign in to Tailscale again/)
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('the Fetch import after a bring-back moves each Fetch recording once', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const [set] = await findKeptSets({shell, mac: MAC})
  await bringBack({shell, client: tvheadend.client, mac: MAC, set, now: NOW})
  const importedFileNames = tvheadend.state.entries.map((entry) => entry.filename?.split('/').pop())
    .filter(Boolean)
  const fetchRecording = {record: 'record54', diskId: '540623765', title: "Show's Night",
    season: 1, episode: 1, start: 1771459200, bytes: 14}
  const plan = importPlan({recordings: [fetchRecording], importedFileNames})
  assert.equal(plan.length, 1)
  assert.equal(read(box, 'tmp/sda1/PVR/record54.mpg'), 'fetch video 54')
  const second = importPlan({recordings: [fetchRecording],
    importedFileNames: [...importedFileNames, plan[0].fileName]})
  assert.equal(second.length, 0)
})

test('a kill at every bring-back change resumes to the same end state', async () => {
  const template = await uninstalledAndReinstalled()
  const reference = await finishedRun(template)
  let kills = 0
  for (const mode of ['before', 'after']) {
    for (let killAt = 1; ; killAt++) {
      const {box, tvheadend} = restored(template)
      const killer = killing({shell: hostShell(box), client: tvheadend.client, killAt, mode})
      const outcome = await runOnce({shell: killer.shell, client: killer.client})
        .then(() => 'finished', (error) => error.killed ? 'killed' : Promise.reject(error))
      if (outcome === 'finished') break
      kills++
      await resume({box, tvheadend})
      assert.deepEqual(endState({box, tvheadend}), reference, `${mode} change ${killAt}`)
    }
  }
  assert.ok(kills >= 20, `only ${kills} kill points`)
})

test('a stop before every action inside the box script resumes to the same end state', async () => {
  const template = await uninstalledAndReinstalled()
  const reference = await finishedRun(template)
  for (const command of SCRIPT_COMMANDS) {
    let stops = 0
    for (let action = 1; ; action++) {
      const {box, tvheadend} = restored(template)
      const shell = hostShell(box, {stopAt: {command, action}})
      const outcome = await runOnce({shell, client: tvheadend.client})
        .then(() => startOnHost(shell))
        .then(() => 'finished', (error) => error.stopped ? 'stopped' : Promise.reject(error))
      if (outcome === 'finished') break
      stops++
      assertNoRecordingLost(box)
      await resume({box, tvheadend})
      assert.deepEqual(endState({box, tvheadend}), reference, `${command} action ${action}`)
    }
    assert.ok(stops >= 1, `${command} never stopped`)
  }
})

test('names already taken get a kept suffix, and the entry plays the renamed recording',
  async () => {
    const {box, tvheadend} = await uninstalledAndReinstalled()
    const data = 'tmp/sda1/freetvbox'
    write(box.root, `${data}/alpine/recordings/Mine.ts`, 'other video')
    write(box.root, `${data}/games/scores.txt`, 'snake=10\npong=5\n')
    write(box.root, `${data}/games/saves/blocks.sav`, 'newer save')
    const shell = hostShell(box)
    const [set] = await findKeptSets({shell, mac: MAC})
    write(box.root, `tmp/sda1/freetvbox-kept/${set.id}/games/scores.txt`,
      'blocks=1200\nsnake=30\npong=2\n')
    await bringBack({shell, client: tvheadend.client, mac: MAC, set, now: NOW})
    assert.equal(read(box, `${data}/alpine/recordings/Mine.ts`), 'other video')
    assert.equal(read(box, `${data}/alpine/recordings/Mine (kept ${set.id}).ts`), 'freetvbox video')
    assert.equal(read(box, `${data}/games/scores.txt`), 'snake=30\npong=5\nblocks=1200\n')
    assert.equal(read(box, `${data}/games/saves/blocks.sav`), 'newer save')
    assert.deepEqual(fs.readdirSync(at(box, `${data}/games/saves`)), ['blocks.sav'])
    assert.deepEqual(fs.readdirSync(at(box, `${data}/games`)).sort(), ['files', 'saves', 'scores.txt'])
    const mine = tvheadend.state.entries.find((entry) => entry.title.eng === MINE_TITLE)
    assert.equal(mine.filename, `/recordings/Mine (kept ${set.id}).ts`)
    assert.equal(fs.existsSync(at(box, 'tmp/sda1/freetvbox-kept')), false)
  })

test('an interrupted bring-back then a changed save or score still finishes', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const data = 'tmp/sda1/freetvbox'
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  assert.equal(box.sh(['bring-back', id]).status, 0)
  assert.equal(box.sh(['bring-back-games', id]).status, 0)
  write(box.root, `${data}/games/saves/blocks.sav`, 'played again since')
  fs.rmSync(at(box, `${data}/games/scores.txt`))
  await resume({box, tvheadend})
  assert.ok(tvheadend.state.entries.some((entry) => entry.title.eng === MINE_TITLE))
  assert.equal(fs.existsSync(at(box, 'tmp/sda1/freetvbox-kept')), false)
})

test('a set whose restore stopped part way is deleted after a yes, with what is still in it', async () => {
  const {box} = await uninstalledAndReinstalled()
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  const set = `tmp/sda1/freetvbox-kept/${id}`
  write(box.root, `${set}/recordings/Second.ts`, 'second video')
  for (;;) {
    assert.equal(box.sh(['bring-back', id], {UNINSTALL_STOP_AT: '2'}).status, 137)
    if (!fs.existsSync(at(box, `${set}/recordings/Mine.ts`)) ||
      !fs.existsSync(at(box, `${set}/recordings/Second.ts`))) break
  }
  assert.match(box.sh(['forget', id]).stdout, /part way/)
  assert.deepEqual(parseKeptList(box.sh(['kept']).stdout).map((kept) => kept.partWay), [true])
  const back = ['Mine.ts', 'Second.ts'].filter((name) => fs.existsSync(at(box, `${DATA}/alpine/recordings/${name}`)))
  const asked = []
  const ui = {...quietUi({}), confirm: async (question) => Boolean(asked.push(question))}
  assert.deepEqual(await deleteKeptSets({shell: hostShell(box), ui, mac: MAC, ids: [id]}), {deleted: true})
  assert.match(asked[0], /The recordings that didn’t come back yet and the settings in it can't be restored/)
  assert.equal(fs.existsSync(at(box, set)), false)
  assert.ok(back.length === 1 && fs.existsSync(at(box, `${DATA}/alpine/recordings/${back[0]}`)))
})

test('the part-way warning says the moved recordings lose their guide entries', () => {
  assert.match(PART_WAY_WARNING, /no guide entries/)
  assert.match(PART_WAY_WARNING, /no installer command links them again/)
  assert.match(PART_WAY_WARNING, /freetvbox install" again first/)
})

test('a backslash in a kept file name survives a clash rename', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  const name = 'Back\\slash'
  write(box.root, `tmp/sda1/freetvbox-kept/${id}/recordings/${name}.ts`, 'slash video')
  write(box.root, `tmp/sda1/freetvbox-kept/${id}/recordings/${name}.edl`, 'slash edl')
  write(box.root, `tmp/sda1/freetvbox/alpine/recordings/${name}.ts`, 'other')
  const shell = hostShell(box)
  await bringBack({shell, client: tvheadend.client, mac: MAC,
    set: (await findKeptSets({shell, mac: MAC}))[0], now: NOW})
  const recordings = 'tmp/sda1/freetvbox/alpine/recordings'
  assert.equal(read(box, `${recordings}/${name} (kept ${id}).ts`), 'slash video')
  assert.equal(read(box, `${recordings}/${name} (kept ${id}).edl`), 'slash edl')
  assert.equal(read(box, `${recordings}/${name}.ts`), 'other')
})

test('a recording and its sidecars get the same suffix when only one of them clashes', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const data = 'tmp/sda1/freetvbox'
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  for (const extension of ['edl', 'nav']) {
    write(box.root, `tmp/sda1/freetvbox-kept/${id}/recordings/Mine.${extension}`, extension)
  }
  write(box.root, `${data}/alpine/recordings/Mine.edl`, 'other edl')
  const shell = hostShell(box)
  await bringBack({shell, client: tvheadend.client, mac: MAC, set: (await findKeptSets({shell,
    mac: MAC}))[0], now: NOW})
  for (const [extension, text] of [['ts', 'freetvbox video'], ['edl', 'edl'], ['nav', 'nav']]) {
    assert.equal(read(box, `${data}/alpine/recordings/Mine (kept ${id}).${extension}`), text)
  }
  assert.equal(read(box, `${data}/alpine/recordings/Mine.edl`), 'other edl')
  assert.equal(fs.existsSync(at(box, `${data}/alpine/recordings/Mine.ts`)), false)
})

test('a clash that appears mid-way renames the moved part of the group too', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const data = 'tmp/sda1/freetvbox'
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  write(box.root, `tmp/sda1/freetvbox-kept/${id}/recordings/Mine.edl`, 'edl')
  for (;;) {
    const stopped = box.sh(['bring-back', id], {UNINSTALL_STOP_AT: '2'})
    assert.equal(stopped.status, 137, stopped.stdout)
    const moved = ['ts', 'edl'].filter((extension) =>
      fs.existsSync(at(box, `${data}/alpine/recordings/Mine.${extension}`)))
    if (moved.length !== 1) continue
    const other = moved[0] === 'ts' ? 'edl' : 'ts'
    write(box.root, `${data}/alpine/recordings/Mine.${other}`, 'clash')
    break
  }
  await resume({box, tvheadend})
  assert.equal(read(box, `${data}/alpine/recordings/Mine (kept ${id}).ts`), 'freetvbox video')
  assert.equal(read(box, `${data}/alpine/recordings/Mine (kept ${id}).edl`), 'edl')
  const mine = tvheadend.state.entries.find((entry) => entry.title.eng === MINE_TITLE)
  assert.equal(mine.filename, `/recordings/Mine (kept ${id}).ts`)
})

test('a copy from an expired request goes at the next connection to the box', async () => {
  const fakeBox = ({installed, requested, keptIds = ''}) => ({
    run: async (command) => command.includes('ls -1 ')
      ? {code: 0, output: keptIds}
      : {code: 0, output: [MAC, installed && 'INSTALLED', requested && 'REQUESTED']
        .filter(Boolean).join('\n')},
  })
  const text = 'freetvbox-kept-settings 1\nend\n'
  fs.rmSync(computerKept(), {recursive: true, force: true})
  await saveComputerCopy({mac: MAC, id: '20261217000001', text})
  await tidyComputerCopies({shell: fakeBox({installed: true, requested: true})})
  assert.deepEqual(await computerCopies(MAC), ['20261217000001'])
  await tidyComputerCopies({shell: fakeBox({installed: true})})
  assert.deepEqual(await computerCopies(MAC), [])
  await saveComputerCopy({mac: MAC, id: '20261217000002', text})
  await tidyComputerCopies({shell: fakeBox({installed: false})})
  await tidyComputerCopies({shell: fakeBox({installed: true})})
  assert.deepEqual(await computerCopies(MAC), ['20261217000002'])
  await saveComputerCopy({mac: MAC, id: '20261217000003', text})
  await tidyComputerCopies({shell: fakeBox({installed: true, keptIds: '20261217000003\n'})})
  assert.deepEqual(await computerCopies(MAC), ['20261217000002', '20261217000003'])
})

test('every installer command that reaches a box tidies the computer copies', () => {
  const source = fs.readFileSync(path.join(SCRIPT, '../../installer/src/install.js'), 'utf8')
  const connect = source.slice(source.indexOf('export const connectToBox'))
  assert.match(connect.slice(0, connect.indexOf('\n}\n')), /await tidy\(\{shell\}\)/)
  const others = fs.readdirSync(path.join(SCRIPT, '../../installer/src'))
    .filter((name) => name !== 'install.js' && name.endsWith('.js'))
    .map((name) => fs.readFileSync(path.join(SCRIPT, '../../installer/src', name), 'utf8'))
  assert.ok(others.every((text) => !/openShell\(|openSshShell\(/.test(text) ||
    /^export const openSshShell|^export const openShell/m.test(text)))
})

test('a games file made before the restore never strands the recordings', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  write(box.root, 'tmp/sda1/freetvbox/games/scores.txt', 'snake=10\n')
  const second = await restoreNewest({shell: hostShell(box), client: tvheadend.client})
  assert.equal(second.brought, true)
  assert.ok(tvheadend.state.entries.some((entry) => entry.title.eng === MINE_TITLE))
})

test('forget refuses a set whose files moved back before its entries were made', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  assert.equal(box.sh(['bring-back', id]).status, 0)
  const refused = box.sh(['forget', id])
  assert.equal(refused.status, 1)
  assert.match(refused.stdout, /part way/)
  assert.ok(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${id}/settings.txt`)))
  await resume({box, tvheadend})
  assert.ok(tvheadend.state.entries.some((entry) => entry.title.eng === MINE_TITLE))
})

test('a recording deleted after its entry exists, or a changed save, never blocks the finish',
  async () => {
    const {box, tvheadend} = await uninstalledAndReinstalled()
    const killer = killing({shell: hostShell(box), client: tvheadend.client, killAt: 99,
      mode: 'before', killOn: /^sh .* forget /})
    await assert.rejects(runOnce(killer), /killed/)
    fs.rmSync(at(box, 'tmp/sda1/freetvbox/alpine/recordings/Mine.ts'))
    write(box.root, 'tmp/sda1/freetvbox/games/saves/blocks.sav', 'a newer save')
    await resume({box, tvheadend})
    assert.equal(fs.existsSync(at(box, 'tmp/sda1/freetvbox-kept')), false)
  })

test('a damaged set is told and left alone, and an older one still gives its recordings', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const older = 'tmp/sda1/freetvbox-kept/20200101000000'
  write(box.root, `${older}/recordings/Older.ts`, 'older video')
  write(box.root, `${older}/dvr/log/older-entry`, dvrEntry({comment: '',
    filename: '/recordings/Older.ts', title: 'Older show'}))
  const [newest] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept')).sort().reverse()
  fs.writeFileSync(at(box, `tmp/sda1/freetvbox-kept/${newest}/settings.txt`), 'damaged')
  fs.rmSync(at(box, `tmp/sda1/freetvbox-kept/${newest}/dvr`), {recursive: true})
  fs.rmSync(computerKept(), {recursive: true})
  const ui = quietUi({confirm: true})
  const shell = hostShell(box)
  const damaged = await restoreNewest({shell, client: tvheadend.client, ui})
  assert.deepEqual(damaged, {brought: false, isUnreadable: true})
  assert.match(ui.said.join('\n'), /can't be read/)
  const result = await restoreNewest({shell, client: tvheadend.client, id: '20200101000000'})
  assert.equal(result.recordings, 1)
  assert.ok(tvheadend.state.entries.some((entry) => entry.title.eng === 'Older show'))
  assert.ok(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${newest}`)))
})

test('TVHeadend refusing a linked entry falls back to an entry without the channel', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  tvheadend.refuseChannels = true
  const shell = hostShell(box)
  const [set] = await findKeptSets({shell, mac: MAC})
  await bringBack({shell, client: tvheadend.client, mac: MAC, set, now: NOW})
  const mine = tvheadend.state.entries.find((entry) => entry.title.eng === MINE_TITLE)
  assert.equal(mine.channel, undefined)
  assert.equal(mine.channelname, '9HD Sydney')
})

test('a channel that is not found keeps the kept set, and the next restore ends it', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const ten = tvheadend.state.channels.pop()
  const offer = () => restoreNewest({shell, client: tvheadend.client})
  const first = await offer()
  assert.equal(first.recordings, 1)
  assert.deepEqual([first.missing.series, first.missing.favourites], [['Gogglebox'], ['10 HD']])
  assert.deepEqual(missingLines(first.missing),
    ['Series recordings: Gogglebox.', 'Favourite channels: 10 HD.'])
  const [set] = await findKeptSets({shell, mac: MAC})
  assert.deepEqual([set.onBox, set.onComputer], [true, true])
  nextStart(box)
  tvheadend.state.channels.push(ten)
  const second = await offer()
  assert.deepEqual(missingItems(second.missing), [])
  assert.equal(tvheadend.state.entries.filter(({filename}) => filename).length, 1)
  assert.deepEqual(tvheadend.state.rules.map(({channel}) => channel), ['new-ten'])
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

const DATA = 'tmp/sda1/freetvbox'

const firstTryWithout = async (gone) => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const at = tvheadend.state.channels.findIndex(({uuid}) => uuid === gone)
  const [channel] = tvheadend.state.channels.splice(at, 1)
  const offer = (options = {}) => restoreNewest({shell, client: tvheadend.client, ...options})
  const first = await offer()
  nextStart(box)
  tvheadend.state.channels.push(channel)
  return {box, tvheadend, shell, offer, first, id}
}

test('a recording deleted after the first try does not stop the second one', async () => {
  const {box, tvheadend, offer} = await firstTryWithout('new-ten')
  tvheadend.state.entries = tvheadend.state.entries.filter(({filename}) => !filename)
  fs.rmSync(at(box, `${DATA}/alpine/recordings/Mine.ts`))
  const second = await offer()
  assert.deepEqual([second.brought, missingItems(second.missing)], [true, []])
  assert.equal(tvheadend.state.entries.filter(({filename}) => filename).length, 0)
  assert.ok(fs.existsSync(at(box, `${DATA}/.kept-restore/ready`)))
})

test('bring-back lists only the files that are there', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  assert.match(box.sh(['bring-back', id]).stdout, /present\trecordings\/Mine\.ts\t/)
  assert.equal(box.sh(['entries-done', id]).status, 0)
  fs.rmSync(at(box, `${DATA}/alpine/recordings/Mine.ts`))
  const again = box.sh(['bring-back', id])
  assert.equal(again.status, 0, again.stdout)
  assert.doesNotMatch(again.stdout, /Mine\.ts/)
})

test('a second try adds what was missing and leaves every newer change alone', async () => {
  const {box, tvheadend, offer, first} = await firstTryWithout('new-nine')
  assert.deepEqual(first.missing.favourites, ['9HD Sydney'])
  assert.deepEqual(first.missing.reminders, ['Future news'])
  const newer = {'settings.conf': 'clock=24\nvolume=9\n', 'favourites.txt': 'mine\t3\tMy pick\n',
    'reminders.txt': `${FUTURE_START}\t${FUTURE_START + 60}\t3\t1\tmine\tMy pick\tMy show\n`,
    'remote-keys.txt': 'up\t11111111\n', 'remote-buttons': 'netflix=games\n', 'dlna-name': 'Den\n',
    'stopped-episodes.txt': 'new new-ten 1 x\n', 'streams.json': '{"streams":[]}\n'}
  for (const [name, text] of Object.entries(newer)) write(box.root, `${DATA}/${name}`, text)
  const upcoming = tvheadend.state.entries.filter(({filename}) => !filename).length
  tvheadend.state.rules = []
  tvheadend.state.entries = tvheadend.state.entries.filter(({title}) => title.eng === 'Future show')
  const second = await offer()
  assert.deepEqual(missingItems(second.missing), [])
  nextStart(box)
  assert.deepEqual(tvheadend.state.rules, [])
  assert.equal(upcoming, 0)
  assert.deepEqual(tvheadend.state.entries.map(({title}) => title.eng), ['Future show'])
  for (const name of ['settings.conf', 'remote-keys.txt', 'remote-buttons', 'dlna-name', 'streams.json']) {
    assert.equal(read(box, `${DATA}/${name}`), newer[name], name)
  }
  assert.equal(read(box, `${DATA}/favourites.txt`), 'mine\t3\tMy pick\nnew-nine\t9\t9HD Sydney\n')
  assert.match(read(box, `${DATA}/reminders.txt`), /My show\n.*\tnew-nine\t9HD Sydney\tFuture news\n$/)
  assert.match(read(box, `${DATA}/stopped-episodes.txt`), /^new new-ten 1 x\nold-entry new-nine /)
})

test('an install with no series and no favourites never hides or deletes a fuller older one', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  const {id: newer, tvheadend} = await again(box)
  const shell = hostShell(box)
  const {lastInstall} = await installSourcesOn({shell, mac: MAC})
  assert.deepEqual(lastInstall.sets, [{id: newer, recordings: 0, hasSettings: false},
    {id, recordings: 1, hasSettings: true}])
  assert.deepEqual(lastInstall.earlier.map((install) => install.id), [newer])
  const {kept} = await throughInstaller({shell, client: tvheadend.client})
  assert.deepEqual([kept.recordings, kept.favourites, kept.rules], [1, 2, 1])
  nextStart(box)
  assert.equal(read(box, `${DATA}/favourites.txt`), 'new-ten\t10\t10 HD\nnew-nine\t9\t9HD Sydney\n')
  assert.deepEqual((await findKeptSets({shell, mac: MAC})).map((set) => set.id), [newer])
})

test('lists of the box that cannot be read stay, the recordings come back, and unread settings wait', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const loops = ['progress.txt', 'pinned.txt', 'favourites.txt'].map((name) => `${box.root}/${DATA}/${name}`)
  for (const file of loops) {
    fs.rmSync(file, {force: true})
    fs.symlinkSync(file, file)
  }
  const across = await throughInstaller({shell: hostShell(box), client: tvheadend.client})
  assert.deepEqual([across.kept.recordings, across.isUnread, across.kept.lost.settings], [1, true, true])
  nextStart(box)
  for (const file of loops) assert.ok(fs.lstatSync(file).isSymbolicLink(), file)
  const [set] = await listKeptSets({shell: hostShell(box), mac: MAC})
  assert.deepEqual([set.id, set.hasSettings], [id, true])
})

test('settings of an earlier install stay on the drive, are named, and come in later', async () => {
  const {box, tvheadend: first, id} = await uninstalledAndReinstalled()
  write(box.root, `${DATA}/favourites.txt`, 'new-nine\t9\t9HD Sydney\n')
  const {id: newer, tvheadend} = await again(box)
  const shell = hostShell(box)
  const across = await throughInstaller({shell, client: tvheadend.client})
  assert.equal(first.state.rules.length + tvheadend.state.rules.length, 0)
  assert.deepEqual([across.kept.recordings, across.kept.favourites], [1, 1])
  const {onDrive, missing} = cameBackOf({across, channels: 2})
  assert.match(onDrive.join(), /^Your settings from an earlier install, .*\. Freetvbox isn’t using them\.$/)
  assert.deepEqual(missing, [])
  nextStart(box)
  const sources = laterSources({sets: await listKeptSets({shell, mac: MAC}), plan: {source: 'none'}})
  assert.deepEqual(sources.lastInstall.sets, [{id, recordings: 0, hasSettings: true}])
  assert.notEqual(id, newer)
  const now = {...await installSourcesOn({shell, mac: MAC}), isInstalled: true}
  assert.deepEqual([now.lastInstall.hasSettings, firstSource(now)], [true, 'fresh'])
  await bringAcross({shell, client: tvheadend.client, mac: MAC, ui: quietUi({}), isLater: true,
    readPlan: async () => ({source: 'none'}), chosen: {sources, answers: {source: 'last-install'}},
    restoreKept: (args) => restoreKeptSet({...args, now: NOW})})
  nextStart(box)
  assert.equal(tvheadend.state.rules.length, 1)
  assert.match(read(box, `${DATA}/favourites.txt`), /^new-ten/)
  assert.equal(read(box, `${DATA}/games/saves/blocks.sav`), 'save')
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('choosing the earlier install takes its settings and leaves those of the last one', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  write(box.root, `${DATA}/favourites.txt`, 'new-nine\t9\t9HD Sydney\n')
  const {id: newer, tvheadend} = await again(box)
  const shell = hostShell(box)
  const across = await throughInstaller({shell, client: tvheadend.client, source: `earlier-${id}`})
  assert.deepEqual([across.kept.favourites, across.kept.rules], [2, 1])
  assert.deepEqual(cameBackOf({across, channels: 2}).onDrive,
    ['Your settings from your last install. Freetvbox isn’t using them.'])
  assert.deepEqual((await findKeptSets({shell, mac: MAC})).map((set) => set.id), [newer])
})

test('a killed second try repeats nothing and loses nothing', async () => {
  const {box, tvheadend, offer, shell} = await firstTryWithout('new-ten')
  const dying = {...shell, run: (command, options) => {
    if (/ forget /.test(command)) throw new Error('killed')
    return shell.run(command, options)
  }}
  assert.equal((await offer({shell: dying})).failed, true)
  nextStart(box)
  write(box.root, `${DATA}/favourites.txt`, 'mine\t3\tMy pick\n')
  assert.equal((await offer()).brought, false)
  assert.equal(read(box, `${DATA}/favourites.txt`), 'mine\t3\tMy pick\n')
  assert.equal(tvheadend.state.rules.length, 1)
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('a kept set can be listed, and deleted only after a yes', async () => {
  const {box, shell, id} = await firstTryWithout('new-ten')
  const [set] = await listKeptSets({shell, mac: MAC})
  assert.deepEqual([set.id, set.isRest, set.hasSettings, set.recordings, set.summary.rules],
    [id, true, true, 0, 1])
  const asked = []
  const ui = (yes) => ({...quietUi({}), confirm: async (question) => { asked.push(question); return yes }})
  assert.deepEqual(await deleteKeptSets({shell, ui: ui(false), mac: MAC, ids: [id]}), {cancelled: true})
  assert.match(asked[0], /^Delete what was kept on \d+ \w+ \d{4}, .*\? The settings in it can't be restored after that\.$/)
  assert.equal((await listKeptSets({shell, mac: MAC})).length, 1)
  assert.deepEqual(await deleteKeptSets({shell, ui: ui(true), mac: MAC, ids: [id]}), {deleted: true})
  assert.deepEqual([await findKeptSets({shell, mac: MAC}), await computerCopies(MAC)], [[], []])
  assert.ok(fs.existsSync(at(box, `${DATA}/alpine/recordings/Mine.ts`)))
})

test('a one-off the recorder does not list, a double favourite and an unreadable entry are told',
  async () => {
    const {box, tvheadend, id} = await uninstalledAndReinstalled()
    const shell = hostShell(box)
    const set = `tmp/sda1/freetvbox-kept/${id}`
    write(box.root, `${set}/dvr/log/broken`, '{"title": {"eng": "Lost"}, "filename": "/recordings/Lost show.ts",')
    write(box.root, `${set}/settings.txt`, read(box, `${set}/settings.txt`)
      .replace('|old-ten\t10\t10 HD\n', '|old-ten\t10\t10 HD\n|other-ten\t15\t10 HD\n')
      .replace(/(\|old-entry )old-nine/, '$1old-gone'))
    const client = {call: async (path, fields) =>
      path === 'dvr/entry/create' && fields.conf.title.eng === 'Future show' ? {}
        : tvheadend.client.call(path, fields)}
    const {missing, notes} = await restoreNewest({shell, client})
    assert.deepEqual([missing.scheduled, missing.favourites, missing.unreadable],
      [['Future show'], [], ['Lost show.ts']])
    assert.match(notes.join('\n'), /same channel as another one now: 10 HD \(number 15\)\./)
    assert.deepEqual(missing.stopped, ['an episode on an unknown channel'])
    assert.equal((await findKeptSets({shell, mac: MAC})).length, 1)
  })

test('a video with a damaged or empty entry comes back under its file name, and the set goes', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const set = `tmp/sda1/freetvbox-kept/${id}`
  write(box.root, `${set}/recordings/Lost show's end.ts`, 'lost video')
  write(box.root, `${set}/recordings/Empty.ts`, 'other video')
  write(box.root, `${set}/dvr/log/broken`, '{"start": 1765000000, "stop": 1765001800, ' +
    '"title": {"eng": "Lo"}, "filename": "/recordings/Lost show\'s end.ts",')
  write(box.root, `${set}/dvr/log/empty`, '')
  const {missing, recordings} = await restoreNewest({shell, client: tvheadend.client})
  assert.equal(recordings, 3)
  assert.deepEqual([missing.renamed.sort(), missing.unreadable], [['Empty', 'Lost show\'s end'], []])
  const lost = tvheadend.state.entries.find(({filename}) => /Lost/.test(filename ?? ''))
  assert.deepEqual([lost.title.eng, lost.start, lost.stop], ['Lost show\'s end', 1765000000, 1765001800])
  assert.ok(fs.existsSync(at(box, `${DATA}/alpine/recordings/Lost show's end.ts`)))
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('a file that was not read at the uninstall is told once and does not hold the set', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const file = `tmp/sda1/freetvbox-kept/${id}/settings.txt`
  write(box.root, file, read(box, file)
    .replace(/file favourites\.txt\n(\|.*\n)+/, 'unread favourites.txt\nunread recording/x\n'))
  const shell = hostShell(box)
  const {missing} = await restoreNewest({shell, client: tvheadend.client})
  assert.deepEqual(missingLines(missing),
    ['Files the box couldn\'t read at the uninstall: favourite channels.'])
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('a series that the recorder does not list afterwards counts as not restored', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const client = {call: async (path, fields) => path === 'dvr/autorec/create' ? {}
    : tvheadend.client.call(path, fields)}
  const [set] = await findKeptSets({shell: hostShell(box), mac: MAC})
  const {missing} = await bringBack({shell: hostShell(box), client, mac: MAC, set, now: NOW})
  assert.deepEqual(missing.series, ['Gogglebox'])
  assert.equal((await findKeptSets({shell: hostShell(box), mac: MAC})).length, 1)
})

test('two favourites that are one channel now do not hold the kept set', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const file = `tmp/sda1/freetvbox-kept/${id}/settings.txt`
  write(box.root, file, read(box, file)
    .replace('|old-ten\t10\t10 HD\n', '|old-ten\t10\t10 HD\n|other-ten\t15\t10 HD\n'))
  const shell = hostShell(box)
  const {missing, notes} = await restoreNewest({shell, client: tvheadend.client})
  assert.deepEqual(missingItems(missing), [])
  assert.match(notes.join('\n'), /10 HD \(number 15\)/)
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('a restore that stops says why and keeps the set', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const broken = {...shell, run: (command) => command.includes(' bring-back ')
    ? {code: 1, output: 'REFUSED Not now.'} : shell.run(command)}
  const stopped = await restoreNewest({shell: broken, client: tvheadend.client})
  assert.deepEqual(stopped, {brought: false, failed: true, reason: 'Not now.'})
  assert.equal((await restoreNewest({shell, client: tvheadend.client})).brought, true)
})

test('nothing kept is marked done or deleted before the recorder has saved its files', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const recorderWait = {seconds: 0.1, pauseMs: 20}
  tvheadend.savesFiles = false
  const stopped = await restoreNewest({shell, client: tvheadend.client, recorderWait})
  assert.equal(stopped.failed, true)
  assert.match(stopped.reason, /TVHeadend didn't save/)
  assert.equal(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${id}/entries.done`)), false)
  assert.match(read(box, `tmp/sda1/freetvbox-kept/${id}/settings.txt`), /^file favourites\.txt$/m)
  assert.deepEqual(await computerCopies(MAC), [id])
  const late = fakeTvheadend(box)
  late.savesFiles = false
  const ran = []
  const saveAll = () => {
    for (const rule of late.state.rules) write(box.root, `${TVHEADEND}/dvr/autorec/${rule.uuid}`, '{}')
    for (const entry of late.state.entries) write(box.root, `${TVHEADEND}/dvr/log/${entry.uuid}`, '{}')
  }
  const watched = {...shell, run: (command, options) => {
    ran.push(command)
    if (ran.filter((item) => item.includes('dvr/autorec')).length === 2) saveAll()
    return shell.run(command, options)
  }}
  const result = await restoreNewest({shell: watched, client: late.client,
    recorderWait: {seconds: 60, pauseMs: 200}})
  assert.equal(result.brought, true, result.reason)
  const saved = ran.findLastIndex((command) => command.includes('dvr/autorec'))
  assert.match(ran[saved], /; sync$/)
  assert.ok(ran.findIndex((command) => command.includes(' entries-done ')) > saved)
})

test('a kill at every change, then the installer again with its own choices, ends the same', async () => {
  const template = await uninstalledAndReinstalled()
  const whole = restored(template)
  await throughInstaller({shell: hostShell(whole.box), client: whole.tvheadend.client})
  await startOnHost(hostShell(whole.box))
  const reference = endWithoutTime(whole)
  assert.equal(reference.entries.length, 2)
  let kills = 0
  for (const mode of ['before', 'after']) {
    for (let killAt = 1; ; killAt++) {
      const {box, tvheadend} = restored(template)
      const killer = killing({shell: hostShell(box), client: tvheadend.client, killAt, mode})
      const outcome = await throughInstaller(deadOnceKilled(killer))
        .then(() => 'finished', (error) => error.killed ? 'killed' : Promise.reject(error))
      if (outcome === 'finished') break
      kills++
      await throughInstaller({shell: hostShell(box), client: tvheadend.client})
      await startOnHost(hostShell(box))
      assert.deepEqual(endWithoutTime({box, tvheadend}), reference, `${mode} change ${killAt}`)
    }
  }
  assert.ok(kills >= 20, `only ${kills} kill points`)
})

const endWithoutTime = ({box, tvheadend}) => {
  fs.rmSync(at(box, `${DATA}/fetch-import.done`), {force: true})
  return endState({box, tvheadend})
}

const deadOnceKilled = ({shell, client}) => {
  const state = {isDead: false}
  const guard = (call) => async (...args) => {
    if (state.isDead) throw Object.assign(new Error('killed'), {killed: true})
    return call(...args).catch((error) => {
      state.isDead ||= error.killed
      throw error
    })
  }
  return {shell: {...shell, run: guard(shell.run), upload: guard(shell.upload)},
    client: {call: guard(client.call)}}
}

const throughInstaller = async ({shell, client, source, ticks, isInstalled = true, recorderWait}) => {
  const sources = {...await installSourcesOn({shell, mac: MAC}), fetch: null, isInstalled}
  const answers = answersFor({sources, source: source ?? firstSource(sources), ticks})
  return bringAcross({shell, client, mac: MAC, ui: quietUi({}), chosen: {answers, sources},
    readPlan: async () => ({source: 'none'}),
    restoreKept: (args) => restoreKeptSet({...args, now: NOW, recorderWait})})
}

const SHORT_WAIT = {seconds: 0.1, pauseMs: 20}

const saveAll = ({box, tvheadend: {state: {rules, entries}}}) => {
  for (const {uuid} of rules) write(box.root, `${TVHEADEND}/dvr/autorec/${uuid}`, '{}')
  for (const {uuid} of entries) write(box.root, `${TVHEADEND}/dvr/log/${uuid}`, '{}')
}

const newRecordingNamedLikeAKeptOne = ({box, tvheadend}) => {
  const filename = '/recordings/Mine.ts'
  write(box.root, `${DATA}/alpine/recordings/Mine.ts`, 'a new and longer video')
  const entry = {uuid: 'fresh-one', title: {eng: 'New show'}, start: 5, stop: 9, channel: 'new-ten', filename,
    files: [{filename}]}
  tvheadend.state.entries.push(entry)
  write(box.root, `${TVHEADEND}/dvr/log/fresh-one`, JSON.stringify({...entry, channelname: '10 HD'}))
}

for (const isEarlier of [false, true]) {
  test(`a new recording with the name of a kept one is never taken for it, ${
    isEarlier ? 'earlier' : 'last'} install first`, async () => {
    const {box, id} = await uninstalledAndReinstalled()
    assert.equal(box.sh(['bring-back', id]).status, 0)
    write(box.root, `${DATA}/favourites.txt`, 'new-nine\t9\t9HD Sydney\n')
    const {tvheadend} = await again(box)
    newRecordingNamedLikeAKeptOne({box, tvheadend})
    await throughInstaller({shell: hostShell(box), client: tvheadend.client,
      source: isEarlier ? `earlier-${id}` : 'last-install'})
    if (fs.existsSync(at(box, `${DATA}/.kept-restore/ready`))) nextStart(box)
    const folder = at(box, `${DATA}/alpine/recordings`)
    const videos = fs.readdirSync(folder).filter((name) => name.endsWith('.ts'))
    const shown = tvheadend.state.entries.filter(({filename}) => filename)
      .map(({filename}) => path.basename(filename))
    assert.deepEqual(videos.filter((name) => !shown.includes(name)), [])
    assert.equal(videos.filter((name) => name.startsWith('Mine')).length, 2)
    assert.equal(read(box, `${DATA}/alpine/recordings/Mine.ts`), 'a new and longer video')
    for (const name of ['deleted.txt', 'progress.txt']) {
      if (fs.existsSync(at(box, `${DATA}/${name}`))) assert.doesNotMatch(read(box, `${DATA}/${name}`), /fresh-one/)
    }
  })
}

test('files that are no recordings never make a good restore fail', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const set = `tmp/sda1/freetvbox-kept/${id}`
  fs.rmSync(at(box, `${set}/recordings/Mine.ts`))
  fs.rmSync(at(box, `${set}/dvr/log/entry-2`))
  assert.equal(fs.readdirSync(at(box, `${set}/recordings/Imported`)).length, 1)
  const {kept, needsRestart} = await throughInstaller({shell: hostShell(box), client: tvheadend.client})
  assert.deepEqual([kept.brought, kept.lost.settings, needsRestart], [true, false, true])
  assert.equal(tvheadend.state.rules.length, 1)
  assert.equal(fs.readdirSync(at(box, `${DATA}/alpine/recordings/Imported`)).length, 1)
  assert.deepEqual(await findKeptSets({shell: hostShell(box), mac: MAC}), [])
})

test('a damaged settings file on the box gives way to the copy on the computer', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const file = `tmp/sda1/freetvbox-kept/${id}/settings.txt`
  write(box.root, file, read(box, file).replace(/\nend\n$/, '\n'))
  const {kept} = await throughInstaller({shell: hostShell(box), client: tvheadend.client})
  assert.deepEqual([kept.brought, kept.recordings, kept.favourites, kept.rules], [true, 1, 2, 1])
  assert.deepEqual(missingItems(kept.missing), [])
  assert.deepEqual(await findKeptSets({shell: hostShell(box), mac: MAC}), [])
})

test('with no whole settings file the recorder folder gives what it has, and the set stays', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const folder = `tmp/sda1/freetvbox-kept/${id}`
  const damaged = read(box, `${folder}/settings.txt`).slice(0, 300)
  write(box.root, `${folder}/settings.txt`, damaged)
  const copy = path.join(computerKept(), id, 'settings.txt')
  fs.writeFileSync(copy, damaged)
  const rule = `${folder}/dvr/autorec/old-rule`
  write(box.root, rule, JSON.stringify({...JSON.parse(read(box, rule)), channel: 'old-nine'}))
  const shell = hostShell(box)
  const {kept} = await throughInstaller({shell, client: tvheadend.client})
  assert.deepEqual([kept.brought, kept.recordings, kept.rules], [true, 1, 1])
  assert.match(missingLines(kept.missing).join(), /^Settings that can't be read any more, from the install of /)
  assert.equal(read(box, `${folder}/settings.txt`), damaged)
  assert.equal(fs.readFileSync(copy, 'utf8'), damaged)
  assert.equal((await installSourcesOn({shell, mac: MAC})).lastInstall, null)
  assert.equal((await throughInstaller({shell, client: tvheadend.client})).kept.brought, false)
})

test('a set with no recording that stops at the wait still gives its pins back', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const set = `tmp/sda1/freetvbox-kept/${id}`
  fs.rmSync(at(box, `${set}/recordings/Mine.ts`))
  tvheadend.savesFiles = false
  const {kept} = await throughInstaller({shell, client: tvheadend.client, recorderWait: SHORT_WAIT})
  assert.equal(kept.lost.settings, true)
  saveAll({box, tvheadend})
  await throughInstaller({shell, client: tvheadend.client})
  nextStart(box)
  assert.equal(read(box, `${DATA}/pinned.txt`), 'series:Gogglebox\n')
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('a recording deleted on the TV after a stop at the wait does not block the set', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  tvheadend.savesFiles = false
  assert.equal((await restoreNewest({shell, client: tvheadend.client, recorderWait: SHORT_WAIT})).failed, true)
  tvheadend.state.entries = tvheadend.state.entries.filter(({filename}) => !filename)
  fs.rmSync(at(box, `${DATA}/alpine/recordings/Mine.ts`))
  saveAll({box, tvheadend})
  const later = await restoreNewest({shell, client: tvheadend.client})
  assert.equal(later.brought, true, later.reason)
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('files that went from a stopped restore into the next kept set keep their title', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  assert.equal(box.sh(['bring-back', id]).status, 0)
  const {tvheadend} = await again(box)
  const shell = hostShell(box)
  assert.equal((await installSourcesOn({shell, mac: MAC})).lastInstall.recordings, 1)
  const across = await throughInstaller({shell, client: tvheadend.client})
  assert.deepEqual([across.kept.recordings, across.kept.lost, missingItems(across.kept.missing)],
    [1, {recordings: 0, settings: false}, []])
  assert.deepEqual(tvheadend.state.entries.map(({title}) => title.eng).sort(), ['Future show', MINE_TITLE])
})

test('places and pins come back also when the older of two sets with one recording goes first', async () => {
  const {box, tvheadend: first, id} = await uninstalledAndReinstalled()
  const dying = {...hostShell(box), upload: async () => { throw new Error('lost') }}
  assert.equal((await restoreNewest({shell: dying, client: first.client})).failed, true)
  write(box.root, `${DATA}/favourites.txt`, 'new-nine\t9\t9HD Sydney\n')
  const {tvheadend} = await again(box)
  const shell = hostShell(box)
  const {kept} = await throughInstaller({shell, client: tvheadend.client, source: `earlier-${id}`})
  nextStart(box)
  const [mine] = tvheadend.state.entries.filter(({filename}) => filename)
  assert.equal(kept.recordings, 1)
  assert.equal(read(box, `${DATA}/progress.txt`), `${mine.uuid}\t60000\t0\n`)
  assert.match(read(box, `${DATA}/pinned.txt`), new RegExp(`^recording:${mine.uuid}$`, 'm'))
})

test('a set stays while a recording it names is in another set', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  assert.equal(box.sh(['bring-back', id]).status, 0)
  const {id: newer, tvheadend} = await again(box)
  const shell = hostShell(box)
  const older = (await findKeptSets({shell, mac: MAC})).find((set) => set.id === id)
  await assert.rejects(bringBack({shell, client: tvheadend.client, mac: MAC, set: older, now: NOW}),
    /is in another kept set/)
  assert.deepEqual((await findKeptSets({shell, mac: MAC})).map((set) => [set.id, set.recordings, set.shared]),
    [[newer, 1, 0], [id, 1, 1]])
  const {lastInstall} = laterSources({sets: await listKeptSets({shell, mac: MAC}), plan: {source: 'none'}})
  assert.equal(lastInstall.recordings, 1)
})

test('an install with only one-offs and remote buttons is offered after the others, and named', async () => {
  const {box, id} = await uninstalledAndReinstalled()
  write(box.root, `${TVHEADEND}/dvr/log/mine-1`, dvrEntry({comment: '', title: 'My one-off',
    start: FUTURE_START, channel: 'old-ten', channelname: '10 HD'}))
  write(box.root, `${DATA}/remote-buttons`, 'netflix=games\n')
  const {id: newer, tvheadend} = await again(box)
  const shell = hostShell(box)
  const {lastInstall} = await installSourcesOn({shell, mac: MAC})
  assert.deepEqual([lastInstall.id, lastInstall.earlier.map((install) => install.id)], [id, [newer]])
  const across = await throughInstaller({shell, client: tvheadend.client})
  assert.match(cameBackOf({across, channels: 2}).onDrive.join(),
    /^Your settings from a later install, .*\. Freetvbox isn’t using them\.$/)
})

test('changes on the TV before the restart stay, joined with what came back', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  await restoreNewest({shell, client: tvheadend.client})
  const [{uuid}] = tvheadend.state.entries.filter(({filename}) => filename)
  const newer = {'progress.txt': 'new-rec\t99\t0\n', 'pinned.txt': 'series:New\n',
    'recorded-episodes.txt': '1700000001 abc.net.au/HQ_1\n1700000002 new/1\n',
    'settings.conf': 'clock=24\nvolume=9\n'}
  const joined = {'progress.txt': `new-rec\t99\t0\n${uuid}\t60000\t0\n`,
    'pinned.txt': `recording:${uuid}\nseries:Gogglebox\nseries:New\n`,
    'recorded-episodes.txt': '1700000001 abc.net.au/HQ_1\n1700000002 new/1\n1700600000 nine.com.au/G_8\n',
    'settings.conf': 'clock=12\nvolume=9\nsubtitles=1\n'}
  for (const [name, text] of Object.entries(newer)) {
    write(box.root, `${DATA}/${name}`, text)
    touchLater(box, `${DATA}/${name}`)
  }
  const {stdout} = box.sh(['export', '-'])
  for (const [name, text] of Object.entries(joined)) {
    assert.ok(stdout.includes(`file ${name}\n${text.replace(/^/gm, '|').replace(/\|$/, '')}`), name)
    assert.equal((await readBoxSetting({shell, name})).output, text.trim(), name)
  }
  nextStart(box)
  for (const [name, text] of Object.entries(joined)) assert.equal(read(box, `${DATA}/${name}`), text, name)
})

const RECORDINGS = {recordings: true, settings: false}
const SETTINGS = {recordings: false, settings: true}

test('recordings alone leave every setting on the box, and settings alone leave the recordings kept',
  async () => {
    const {box, tvheadend, id} = await uninstalledAndReinstalled()
    const shell = hostShell(box)
    const restore = (wanted) => restoreNewest({shell, client: tvheadend.client, wanted})
    const before = read(box, `${DATA}/settings.conf`)
    assert.equal((await restore(RECORDINGS)).recordings, 1)
    nextStart(box)
    assert.equal(read(box, `${DATA}/settings.conf`), before)
    assert.equal(tvheadend.state.rules.length, 0)
    assert.deepEqual(tvheadend.state.entries.map(({title}) => title.eng), [MINE_TITLE])
    assert.equal(fs.existsSync(at(box, `${DATA}/favourites.txt`)), false)
    assert.equal(fs.existsSync(at(box, `${DATA}/games/saves/blocks.sav`)), false)
    assert.match(read(box, `${DATA}/progress.txt`), /\t60000\t0/)
    const [left] = await listKeptSets({shell, mac: MAC})
    assert.deepEqual([left.id, left.recordings, left.hasSettings, left.isRest], [id, 0, true, false])

    const other = await uninstalledAndReinstalled()
    const otherShell = hostShell(other.box)
    await restoreNewest({shell: otherShell, client: other.tvheadend.client, wanted: SETTINGS})
    nextStart(other.box)
    assert.equal(read(other.box, `${DATA}/settings.conf`), 'clock=12\nvolume=5\nsubtitles=1\n')
    assert.equal(read(other.box, `${DATA}/games/saves/blocks.sav`), 'save')
    assert.equal(other.tvheadend.state.rules.length, 1)
    assert.deepEqual(other.tvheadend.state.entries.map(({title}) => title.eng), ['Future show'])
    assert.ok(fs.existsSync(at(other.box, `tmp/sda1/freetvbox-kept/${other.id}/recordings/Mine.ts`)))
    const [waiting] = await listKeptSets({shell: otherShell, mac: MAC})
    assert.deepEqual([waiting.recordings, waiting.hasSettings], [1, false])
  })

test('the parts restored apart, in either order, end like the whole set', async () => {
  const template = await uninstalledAndReinstalled()
  const reference = await finishedRun(template)
  for (const order of [[RECORDINGS, SETTINGS], [SETTINGS, RECORDINGS]]) {
    const {box, tvheadend} = restored(template)
    const shell = hostShell(box)
    for (const wanted of order) {
      await runOnce({shell, client: tvheadend.client, wanted})
      await startOnHost(shell)
    }
    assert.deepEqual(endState({box, tvheadend}), reference)
  }
})

test('a kill at every change of a part keeps the other part, and both still come back', async () => {
  const template = await uninstalledAndReinstalled()
  const reference = await finishedRun(template)
  for (const order of [[RECORDINGS, SETTINGS], [SETTINGS, RECORDINGS]]) {
    for (const mode of ['before', 'after']) {
      for (let killAt = 1; ; killAt++) {
        const {box, tvheadend} = restored(template)
        const killer = killing({shell: hostShell(box), client: tvheadend.client, killAt, mode})
        const outcome = await runOnce({...killer, wanted: order[0]})
          .then(() => 'finished', (error) => error.killed ? 'killed' : Promise.reject(error))
        if (outcome === 'finished') break
        assertNoRecordingLost(box)
        const shell = hostShell(box)
        for (const wanted of order) {
          await runOnce({shell, client: tvheadend.client, wanted})
          await startOnHost(shell)
        }
        assert.deepEqual(endState({box, tvheadend}), reference, `${mode} change ${killAt}`)
      }
    }
  }
})

test('what did not match waits beside the recordings, and both come back later', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const restore = (wanted) => restoreNewest({shell, client: tvheadend.client, wanted})
  const ten = tvheadend.state.channels.pop()
  assert.deepEqual((await restore(SETTINGS)).missing.series, ['Gogglebox'])
  nextStart(box)
  const [left] = await listKeptSets({shell, mac: MAC})
  assert.deepEqual([left.isRest, left.hasSettings, left.recordings], [true, true, 1])
  tvheadend.state.channels.push(ten)
  assert.equal((await restore(RECORDINGS)).recordings, 1)
  nextStart(box)
  assert.equal(tvheadend.state.rules.length, 0)
  assert.deepEqual(missingItems((await restore(SETTINGS)).missing), [])
  assert.deepEqual(tvheadend.state.rules.map(({name}) => name), ['Gogglebox'])
  assert.deepEqual(await findKeptSets({shell, mac: MAC}), [])
})

test('each source, with and without each kind of recording, changes only what was chosen', async () => {
  const template = await uninstalledAndReinstalled()
  for (const source of ['last-install', 'file', 'fresh', 'fetch']) {
    for (const keeps of [true, false]) {
      for (const fetches of [true, false]) {
        const {box, tvheadend} = restored(template)
        const before = read(box, `${DATA}/settings.conf`)
        const shell = hostShell(box)
        const across = await bringAcross({shell, client: tvheadend.client, mac: MAC,
          ui: quietUi({}), readPlan: async () => ({...FETCH_PLAN, currentSettings: before}),
          chosen: {backup: {name: 'a.json', backup: BACKUP}, sources: SOURCES(template.id),
            answers: {source, 'restore-recordings': keeps, 'import-recordings': fetches,
              ...(source === 'fetch' && {'import-settings': true})}}})
        await startOnHost(shell)
        const name = `${source}, ${keeps}, ${fetches}`
        const conf = {'last-install': 'clock=12\nvolume=5\nsubtitles=1\n',
          file: `${before}zoom=3\n`, fresh: before, fetch: `${before}subtitles=0\n`}[source]
        assert.equal(read(box, `${DATA}/settings.conf`), conf, name)
        const isThere = (file) => fs.existsSync(at(box, file))
        assert.equal(isThere(`${DATA}/alpine/recordings/Mine.ts`), keeps, name)
        assert.equal(isThere('tmp/sda1/PVR/record54.mpg'), !fetches, name)
        assert.equal(tvheadend.state.rules.length, source === 'last-install' ? 1 : 0, name)
        const sets = await listKeptSets({shell, mac: MAC})
        const expected = [keeps ? 0 : 1, source !== 'last-install']
        assert.deepEqual(sets.map((set) => [set.recordings, set.hasSettings]),
          keeps && source === 'last-install' ? [] : [expected], name)
        const view = cameBackOf({across, channels: 2})
        assert.deepEqual(view.missing, [], name)
        assert.equal(view.onDrive.length, (keeps ? 0 : 1) + (fetches ? 0 : 1) +
          (source === 'last-install' ? 0 : 1) + (source === 'fetch' ? 0 : 1), name)
      }
    }
  }
})

const SOURCES = (id) => ({lastInstall: {recordings: 1, hasSettings: true, isOnComputer: false,
  sets: [{id, recordings: 1, hasSettings: true}]},
  fetch: {recordings: 1, hasSettings: true}})

const FETCH_PLAN = {source: 'websql', relink: [], series: [], favourites: [], existingFavourites: [],
  recordings: [{record: 'record54', diskId: '540623765', title: 'Fetch show', bytes: 14,
    start: 1771459200, stop: 1771462800, fileName: 'Fetch show.ts'}],
  context: {index: channelIndex({channels: [], services: []}), guideTitles: new Map(), uriPrefixes: new Map()},
  settings: [{key: 'subtitles', value: 0, action: 'add'}], parental: null}

const BACKUP = {...goodBackup(), settings: {zoom: '3'}, favourites: [], hidden_channels: [], series: [],
  priority: [], remote_buttons: {}, remote_keys: undefined}

const again = async (box) => {
  for (const name of ['boot.sh', 'boot.sh.good']) {
    fs.copyFileSync(BOOT_SCRIPT, at(box, `root/freetvbox/${name}`))
  }
  write(box.root, 'root/freetvbox/hook.so', 'hook')
  write(box.root, 'root/freetvbox/memconfig.original', `${STOCK}\n`)
  for (const copy of [box.p1, box.p2]) {
    fs.writeFileSync(copy, `MEMCONFIG=${INSTALLED}\nRUNLEVEL=4\nMIGHTYTEST=alpha\n`)
  }
  await new Promise((resolve) => setTimeout(resolve, 1100))
  const text = box.sh(['export', '-']).stdout
  const id = /^plan_id=(\d+)$/m.exec(requestOk(box, 'a').stdout)[1]
  assert.equal(boot(box).status, 0)
  await saveComputerCopy({mac: MAC, id, text})
  reinstall(box)
  return {id, tvheadend: fakeTvheadend(box)}
}

const touchLater = (box, file) => fs.utimesSync(at(box, file), NOW + 1e8, NOW + 1e8)

test('an uninstall before the restart keeps the restored settings that still wait', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  await restoreNewest({shell: hostShell(box), client: tvheadend.client})
  const {id} = await again(box)
  const text = read(box, `tmp/sda1/freetvbox-kept/${id}/settings.txt`)
  for (const line of ['|new-ten\t10\t10 HD', '|clock=12', 'marker dlna-disabled']) {
    assert.ok(text.includes(`\n${line}\n`), line)
  }
  assert.match(text, /^file reminders\.txt\n\|.*Future news$/m)
})

test('favourites changed before the restart stay, with the restored ones after them', async () => {
  for (const isKept of [false, true]) {
    const {box, tvheadend} = await uninstalledAndReinstalled()
    await restoreNewest({shell: hostShell(box), client: tvheadend.client})
    write(box.root, `${DATA}/favourites.txt`, 'mine\t3\tMy pick\nnew-nine\t9\t9HD Sydney\n')
    touchLater(box, `${DATA}/favourites.txt`)
    const joined = ['mine\t3\tMy pick', 'new-nine\t9\t9HD Sydney', 'new-ten\t10\t10 HD']
    if (isKept) {
      const {stdout} = box.sh(['export', '-'])
      assert.ok(stdout.includes(joined.map((line) => `|${line}\n`).join('')), stdout)
      continue
    }
    assert.deepEqual(await readFavourites({shell: hostShell(box)}), joined)
    nextStart(box)
    assert.equal(read(box, `${DATA}/favourites.txt`), `${joined.join('\n')}\n`)
  }
})

test('Fetch favourites and settings chosen before the restart are the ones used after it', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  await restoreNewest({shell, client: tvheadend.client})
  await writeFavourites({shell, text: 'fetch\t7\tFrom Fetch\n'})
  await writeSettings({shell, text: `${await readSettings({shell})}\nzoom=1\n`})
  nextStart(box)
  assert.equal(read(box, `${DATA}/favourites.txt`), 'fetch\t7\tFrom Fetch\n')
  assert.match(read(box, `${DATA}/settings.conf`), /clock=12\n[^]*zoom=1\n/)
})

test('the folder name of a kept set is UTC, also when the TV asks in local time', () => {
  const box = makeBox()
  const before = Date.now()
  const {stdout} = spawnSync('sh', [SCRIPT, 'request', 'a'], {encoding: 'utf8',
    env: {...box.environment, TZ: 'AEST-10AEDT,M10.1.0,M4.1.0/3'}})
  const [, year, month, day, hour, minute, second] =
    /^plan_id=(\d{4})(\d\d)(\d\d)(\d\d)(\d\d)(\d\d)$/m.exec(stdout)
  const made = Date.parse(`${year}-${month}-${day}T${hour}:${minute}:${second}Z`)
  assert.ok(made >= before - 1000 && made <= Date.now(), stdout)
})

test('the plan names what it replaces when the box already has favourites', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  write(box.root, 'tmp/sda1/freetvbox/favourites.txt', 'x\t1\tOne\n')
  const ui = quietUi({})
  await restoreNewest({shell: hostShell(box), client: tvheadend.client, ui})
  assert.match(ui.said.join('\n'), /Replaces.*favourite channels/)
  assert.match(ui.said.join('\n'), /Not kept parental lock and Settings PIN \(set them again on the TV\)/)
})

test('a settings copy on the computer alone brings back the settings and series recordings', async () => {
  const {box, tvheadend} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  const [set] = await findKeptSets({shell, mac: MAC})
  const forget = box.sh(['forget', set.id])
  assert.equal(forget.status, 0, forget.stdout)
  const [computerOnly] = await findKeptSets({shell, mac: MAC})
  assert.equal(computerOnly.onBox, false)
  await bringBack({shell, client: tvheadend.client, mac: MAC, set: computerOnly, now: NOW})
  nextStart(box)
  assert.equal(tvheadend.state.entries.filter((entry) => entry.filename).length, 0)
  assert.equal(tvheadend.state.rules.length, 1)
  assert.equal(read(box, 'tmp/sda1/freetvbox/dlna-name'), DLNA_NAME)
  assert.deepEqual(await computerCopies(MAC), [])
})

test('a copy on the computer that cannot shrink stops the restore before the box changes', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  assert.equal(box.sh(['forget', id]).status, 0)
  const folder = path.join(computerKept(), id)
  fs.mkdirSync(path.join(folder, 'settings.txt.tmp'))
  const stopped = await restoreNewest({shell, client: tvheadend.client})
  assert.equal(stopped.failed, true)
  assert.equal(fs.existsSync(at(box, `${DATA}/.kept-restore/ready`)), false)
  assert.equal(fs.existsSync(at(box, `${DATA}/kept-restored`)), false)
  fs.rmdirSync(path.join(folder, 'settings.txt.tmp'))
  assert.equal((await restoreNewest({shell, client: tvheadend.client})).brought, true)
})

test('a whole copy left after its restore only adds to newer favourites', async () => {
  const {box, tvheadend, id} = await uninstalledAndReinstalled()
  const shell = hostShell(box)
  assert.equal(box.sh(['forget', id]).status, 0)
  const text = fs.readFileSync(path.join(computerKept(), id, 'settings.txt'), 'utf8')
  assert.equal((await restoreNewest({shell, client: tvheadend.client})).brought, true)
  nextStart(box)
  await saveComputerCopy({mac: MAC, id, text})
  write(box.root, `${DATA}/favourites.txt`, 'mine\t3\tMy pick\n')
  write(box.root, `${DATA}/settings.conf`, 'clock=24\n')
  assert.equal((await restoreNewest({shell, client: tvheadend.client})).brought, true)
  nextStart(box)
  assert.match(read(box, `${DATA}/favourites.txt`), /^mine\t3\tMy pick\n/)
  assert.equal(read(box, `${DATA}/settings.conf`), 'clock=24\n')
})

test('forget deletes only an exact kept set and refuses a link', async () => {
  const {box} = await uninstalledAndReinstalled()
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  for (const bad of ['..', '../freetvbox', 'abc']) {
    assert.equal(box.sh(['forget', bad]).status, 4, `forget "${bad}"`)
  }
  fs.symlinkSync(at(box, 'tmp/sda1/PVR'), at(box, 'tmp/sda1/freetvbox-kept/20990101000000'))
  assert.equal(box.sh(['forget', '20990101000000']).status, 4)
  assert.equal(read(box, 'tmp/sda1/PVR/record54.mpg'), 'fetch video 54')
  assert.equal(box.sh(['forget', id, '--brought-back']).status, 1)
  assert.ok(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${id}/recordings/Mine.ts`)))
  assert.equal(box.sh(['forget', id]).status, 0)
  assert.equal(fs.existsSync(at(box, `tmp/sda1/freetvbox-kept/${id}`)), false)
})

const uninstalledAndReinstalled = async () => {
  fs.rmSync(computerKept(), {recursive: true, force: true})
  const box = makeBox()
  const exported = box.sh(['export', '-'])
  const request = requestOk(box, 'a')
  const id = /^plan_id=(\d+)$/m.exec(request.stdout)[1]
  assert.equal(boot(box).status, 0)
  assertUninstalled(box, {runlevel: '1'})
  await saveComputerCopy({mac: MAC, id, text: exported.stdout})
  reinstall(box)
  return {box, tvheadend: fakeTvheadend(box), id}
}

const fakeTvheadend = (box) => {
  const state = {
    channels: [{uuid: 'new-nine', name: '9HD Sydney', number: 9, services: []},
      {uuid: 'new-ten', name: '10 HD', number: 10, services: []}],
    configs: [{uuid: 'new-config', name: ''}],
    events: [{eventId: 501, channelUuid: 'new-nine', start: FUTURE_START + 60}],
    entries: [],
    rules: [],
  }
  const grids = {
    'channel/grid': () => state.channels,
    'mpegts/service/grid': () => [],
    'dvr/config/grid': () => state.configs,
    'dvr/entry/grid_finished': () => state.entries.filter((entry) => entry.filename),
    'dvr/entry/grid_upcoming': () => state.entries.filter((entry) => !entry.filename),
    'dvr/entry/grid_failed': () => [],
    'dvr/entry/grid_removed': () => [],
    'dvr/autorec/grid': () => state.rules,
    'epg/events/grid': () => state.events,
  }
  const call = async (apiPath, fields) => {
    const route = apiPath.split('?')[0]
    if (!fields) return {entries: structuredClone(grids[route]())}
    const conf = structuredClone(fields.conf)
    if (route === 'dvr/entry/create') {
      if (fake.refuseChannels && conf.channel) {
        throw Object.assign(new Error('HTTP 400'), {status: 400})
      }
      if (!conf.channel && !conf.channelname) return {}
      const uuid = idOf(['entry', conf.title.eng, conf.start, conf.files?.[0]?.filename])
      state.entries.push({...conf, uuid, filename: conf.files?.[0]?.filename})
      if (fake.savesFiles) save('log', state.entries.at(-1))
      return {uuid}
    }
    if (route === 'dvr/autorec/create') {
      const uuid = idOf(['rule', conf.name, conf.channel])
      state.rules.push({...conf, uuid})
      if (fake.savesFiles) save('autorec', state.rules.at(-1))
      return {uuid}
    }
    throw new Error(`unexpected ${route}`)
  }
  const save = (folder, conf) =>
    write(box.root, `${TVHEADEND}/dvr/${folder}/${conf.uuid}`, JSON.stringify(conf))
  const fake = {state, savesFiles: true, client: {call}}
  return fake
}

const killing = ({shell, client, killAt, mode, killOn}) => {
  let count = 0
  const counted = async (change, command = '') => {
    if (killOn?.test(command)) throw Object.assign(new Error('killed'), {killed: true})
    if (mode === 'before' && ++count === killAt) throw Object.assign(new Error('killed'), {killed: true})
    const result = await change()
    if (mode === 'after' && ++count === killAt) throw Object.assign(new Error('killed'), {killed: true})
    return result
  }
  return {
    shell: {...shell,
      run: async (command, options) => changes(command)
        ? counted(() => shell.run(command, options), command)
        : shell.run(command, options),
      upload: (options) => counted(() => shell.upload(options))},
    client: {call: (apiPath, fields) => fields
      ? counted(() => client.call(apiPath, fields))
      : client.call(apiPath)},
  }
}

const changes = (command) => /mkdir|bring-back|entries-done|forget|kept-restored/.test(command)

const runOnce = async ({shell, client, wanted}) => {
  const [set] = await findKeptSets({shell, mac: MAC})
  if (set) await bringBack({shell, client, mac: MAC, set, wanted, now: NOW})
}

const restoreNewest = async ({shell, client, ui = quietUi({}), ...options}) => {
  const [newest] = await findKeptSets({shell, mac: MAC})
  if (!newest) return {brought: false}
  return restoreKeptSet({shell, client, ui, mac: MAC, id: newest.id, now: NOW, ...options})
}

const resume = async ({box, tvheadend}) => {
  const shell = hostShell(box)
  await runOnce({shell, client: tvheadend.client})
  await startOnHost(shell)
}

const startOnHost = async (shell) => {
  const {output} = await shell.run('[ -f /tmp/sda1/freetvbox/.kept-restore/ready ] && echo READY')
  if (!output.includes('READY')) return
  const {code} = await shell.run('sh /root/freetvbox/uninstall.sh restore-settings ')
  assert.equal(code, 0)
}

const nextStart = (box) => assert.equal(box.sh(['restore-settings']).status, 0)

const quietUi = ({confirm, answer = 'n'}) => {
  const said = []
  const say = (text = '') => said.push(String(text))
  return {said, step: async (label, action) => action(), confirm: async () => confirm,
    ask: async () => answer, title: say, info: say, warn: say, line: say,
    table: (rows) => rows.forEach((row) => say(row.join(' ')))}
}

const finishedRun = async (template) => {
  const run = restored(template)
  await resume(run)
  return endState(run)
}

const restored = (template) => {
  const snapshot = template.snapshot || (template.snapshot = snapshotOf(template.box.root))
  fs.rmSync(template.box.root, {recursive: true, force: true})
  fs.cpSync(snapshot, template.box.root, {recursive: true, verbatimSymlinks: true})
  restoreComputerCopy(template)
  return {box: template.box, tvheadend: fakeTvheadend(template.box)}
}

const snapshotOf = (root) => {
  const snapshot = fs.mkdtempSync(path.join(os.tmpdir(), 'round-trip-'))
  fs.cpSync(root, snapshot, {recursive: true, verbatimSymlinks: true})
  return snapshot
}

const computerKept = () => path.join(process.env.FREETVBOX_HOME, 'boxes', MAC.replace(/:/g, '-'),
  'kept')

const restoreComputerCopy = (template) => {
  const kept = computerKept()
  template.computerSnapshot ||= snapshotOf(kept)
  fs.rmSync(kept, {recursive: true, force: true})
  fs.cpSync(template.computerSnapshot, kept, {recursive: true})
}

const endState = ({box, tvheadend}) => ({
  tree: treeHashes(box.root, ['tools', 'env-writes', 'reboots', 'ram-note', 'mounts']),
  entries: tvheadend.state.entries.map(({uuid, title, filename, channel, start}) =>
    ({uuid, title: title.eng, filename, channel, start})).sort(byUuid),
  rules: tvheadend.state.rules.map(({uuid, name, channel}) => ({uuid, name, channel})).sort(byUuid),
  computer: fs.existsSync(computerKept()) ? fs.readdirSync(computerKept()) : [],
})

const assertNoRecordingLost = (box) => {
  const places = ['tmp/sda1/freetvbox/alpine/recordings/Mine.ts',
    ...fs.existsSync(at(box, 'tmp/sda1/freetvbox-kept'))
      ? fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
        .map((id) => `tmp/sda1/freetvbox-kept/${id}/recordings/Mine.ts`)
      : []]
  assert.ok(places.some((place) => fs.existsSync(at(box, place))), 'Mine.ts is gone')
}

const byUuid = (a, b) => a.uuid.localeCompare(b.uuid)

const idOf = (parts) => crypto.createHash('md5').update(JSON.stringify(parts)).digest('hex')
  .slice(0, 12)
