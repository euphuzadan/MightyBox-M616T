import {describe, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {IMPORTED_NAME, STOCK, STOPPED, assertUninstalled, at, boot, envOf, makeBox, read, reinstall, requestOk,
  resumeUntilDone, write, writeTool} from './uninstall-fixtures.js'
import {goBack, onlyInBoxShell, remove, stuckBox} from './stuck-box.js'

const {existingCommand} = await import('../src/install.js')
const {importRecordings} = await import('../src/fetch-recordings.js')
const {startAndFollow} = await import('../src/uninstall.js')

const DATA = 'tmp/sda1/freetvbox'
const RECORDINGS = `${DATA}/alpine/recordings`
const STEPS = ['check', 'fetch', 'keep', 'delete', 'trim', 'splash', 'boot-settings', 'hook', 'restart']
const NEVER = {UNINSTALL_NEVER_STARTS: '1'}

const filesOf = (folder) => fs.readdirSync(folder, {withFileTypes: true}).flatMap((entry) => {
  const file = path.join(folder, entry.name)
  if (entry.isDirectory()) return filesOf(file)
  return entry.isFile() ? [file] : []
})

const contentsOf = (box) => filesOf(at(box, 'tmp')).map((file) => fs.readFileSync(file, 'utf8'))

const FETCH_FILES = ['fetch video 54', 'mda 54', 'nav 54', 'fetch duplicate 44', 'mda 44', 'orphan mda']
const OWN_FILES = ['freetvbox video', 'save', 'rom', 'blocks=1200\n']

const nothingLost = (box, what, wanted = [...FETCH_FILES, ...OWN_FILES]) => {
  const there = contentsOf(box)
  assert.deepEqual(wanted.filter((text) => !there.includes(text)), [], what)
}

const withoutRead = (folder, mode = 0o000) => ({
  away: (box) => { if (fs.existsSync(at(box, folder))) fs.chmodSync(at(box, folder), mode) },
  back: (box) => { if (fs.existsSync(at(box, folder))) fs.chmodSync(at(box, folder), 0o755) },
})

const DRIVE_FAULTS = {
  'the drive is gone': {
    away: (box) => {
      box.savedMounts = fs.readFileSync(box.mounts, 'utf8')
      fs.writeFileSync(box.mounts, '')
      fs.renameSync(at(box, 'tmp/sda1'), at(box, 'tmp/away'))
      fs.mkdirSync(at(box, 'tmp/sda1'))
    },
    back: (box) => {
      fs.rmSync(at(box, 'tmp/sda1'), {recursive: true})
      fs.renameSync(at(box, 'tmp/away'), at(box, 'tmp/sda1'))
      fs.writeFileSync(box.mounts, box.savedMounts)
    },
  },
  'the drive can\'t be read': withoutRead('tmp/sda1'),
  'the Freetvbox folder can\'t be read': withoutRead(DATA),
  'the alpine folder can\'t be read': withoutRead(`${DATA}/alpine`),
  'the recordings can\'t be read': withoutRead(RECORDINGS),
  'the game saves can\'t be read': withoutRead(`${DATA}/games`),
}

const screenOf = (box) => fs.existsSync(at(box, 'root/freetvbox/uninstall/screen'))
  ? read(box, 'root/freetvbox/uninstall/screen') : ''

const filesOfFolder = (box) => {
  const locked = []
  const walk = (folder) => {
    if ((fs.statSync(folder).mode & 0o500) !== 0o500) {
      fs.chmodSync(folder, 0o755)
      locked.push(folder)
    }
    for (const entry of fs.readdirSync(folder, {withFileTypes: true})) {
      if (entry.isDirectory()) walk(path.join(folder, entry.name))
    }
  }
  walk(at(box, 'tmp'))
  return locked
}

const isWaiting = (box) => fs.existsSync(at(box, 'root/freetvbox/uninstall/requested'))

describe('nothing is lost when the drive fails', {concurrency: 4}, () => {
for (const level of ['a', 'b', 'c']) {
  const wanted = level === 'b' ? FETCH_FILES : [...FETCH_FILES, ...OWN_FILES]
  for (const [name, fault] of Object.entries(DRIVE_FAULTS)) {
    test(`uninstall ${level}: ${name} at each step`, onlyInBoxShell, () => {
      for (const [index, step] of STEPS.entries()) {
        const box = makeBox()
        const what = `${name} at ${step}`
        requestOk(box, level)
        if (index) assert.equal(boot(box, {UNINSTALL_STOP_AFTER: STEPS[index - 1]}).status, STEPS[index - 1] === 'restart' ? 0 : STOPPED)
        if (!isWaiting(box)) continue
        fault.away(box)
        box.sh(['run'], {UNINSTALL_STOP_AFTER: step})
        fault.back(box)
        nothingLost(box, what, wanted)
        for (let tries = 0; tries < 5 && isWaiting(box); tries += 1) box.sh(['run'])
        nothingLost(box, what, wanted)
        fs.rmSync(box.root, {recursive: true, force: true})
      }
    })
  }
}

test('three different faults one after the other lose nothing, in every order', onlyInBoxShell, () => {
  const faults = ['the drive is gone', 'the alpine folder can\'t be read', 'the recordings can\'t be read']
  const orders = faults.flatMap((first) => faults.filter((name) => name !== first).map((second) =>
    [first, second, faults.find((name) => ![first, second].includes(name))]))
  for (const order of orders) {
    for (const start of ['check', 'fetch', 'keep']) {
      const box = makeBox()
      requestOk(box, 'a')
      boot(box, {UNINSTALL_STOP_AFTER: start})
      for (const name of order) {
        DRIVE_FAULTS[name].away(box)
        box.sh(['run'], {UNINSTALL_STOP_AFTER: 'keep'})
        DRIVE_FAULTS[name].back(box)
        nothingLost(box, `${order.join(', ')} from ${start}`)
      }
      for (let tries = 0; tries < 5 && isWaiting(box); tries += 1) box.sh(['run'])
      nothingLost(box, `${order.join(', ')} from ${start}, at the end`)
    }
  }
})

test('a drive that can\'t be read gives no counts and takes no request', () => {
  for (const name of Object.keys(DRIVE_FAULTS)) {
    const box = makeBox()
    DRIVE_FAULTS[name].away(box)
    const summary = box.sh(['summary', 'b']).stdout
    const request = box.sh(['request', 'b'])
    DRIVE_FAULTS[name].back(box)
    assert.match(summary, /^blocked=(The hard disk (can't be read|wasn't found)|Some recordings or game saves can't be read)/m, name)
    assert.doesNotMatch(summary, /recordings=/, name)
    assert.equal(request.status, 5, name)
    assert.equal(isWaiting(box), false, name)
    nothingLost(box, name)
  }
})

test('a folder with recordings that stays unreadable goes aside as it is, and is never deleted', () => {
  for (const folder of [`${RECORDINGS}/Series`, `${DATA}/games/saves`]) {
    const box = makeBox()
    write(box.root, `${RECORDINGS}/Series/Episode.ts`, 'an episode')
    fs.chmodSync(at(box, folder), 0o000)
    assert.equal(box.sh(['request', 'b']).status, 5, folder)
    requestOk(box, 'c')
    assert.equal(boot(box).status, 0, folder)
    const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
    fs.chmodSync(at(box, folder.replace(folder.startsWith(RECORDINGS) ? `${DATA}/alpine` : DATA, `tmp/sda1/freetvbox-kept/${id}`)), 0o755)
    nothingLost(box, folder, [...FETCH_FILES, ...OWN_FILES, 'an episode'])
  }
})

const makeUnreadableEntry = (box, name) => {
  const ls = spawnSync('sh', ['-c', 'command -v ls'], {encoding: 'utf8'}).stdout.trim()
  writeTool(box.tools, 'ls', `for last; do :; done
${ls} "$@"; code=$?
case "$last" in ${name}) echo "ls: $last/record44.mpg: Input/output error" >&2; exit 1 ;; esac
exit $code`)
}

const finish = (box, tries = 5) => {
  for (let left = tries; left > 0 && isWaiting(box); left -= 1) box.sh(['run'])
}

test('one file of Fetch that can\'t be read stops no uninstall', () => {
  for (const level of ['a', 'b', 'c']) {
    const box = makeBox()
    makeUnreadableEntry(box, '*/PVR')
    assert.doesNotMatch(box.sh(['summary', level]).stdout, /blocked/, level)
    requestOk(box, level)
    assert.equal(boot(box).status, 0, level)
    assertUninstalled(box, {runlevel: level === 'c' ? '4' : '1'})
    nothingLost(box, level, level === 'b' ? FETCH_FILES : [...FETCH_FILES, ...OWN_FILES])
  }
})

test('a folder that stays unreadable refuses one request, then "keep" goes on with everything kept', () => {
  for (const folder of ['tmp/sda1/PVR', `${RECORDINGS}/Imported`, `${DATA}/alpine/var/lib/tvheadend/dvr/log`,
    `${DATA}/fetch-relink-hold`]) {
    const box = makeBox()
    write(box.root, `${DATA}/fetch-relink-hold/held`, 'held recording')
    write(box.root, `${DATA}/fetch-relink-hold/held.json`, '{}')
    const fault = withoutRead(folder, 0o300)
    fault.away(box)
    const first = box.sh(['request', 'a'])
    assert.equal(first.status, 5, folder)
    assert.match(first.stdout, new RegExp('^REFUSED A folder on the hard disk can\'t be read\\. Restart the box, then ' +
      'uninstall again\\. If it still can\'t be read, the uninstall goes on, and all recordings stay on the hard ' +
      'disk, but the Fetch software doesn\'t show them\\.$', 'm'))
    assert.match(box.sh(['summary', 'a']).stdout, /^fetch_recordings=0$/m)
    assert.match(requestOk(box, 'a').stdout, /^fetch_recordings=0$/m)
    assert.equal(boot(box).status, 0, `${folder}: ${screenOf(box)}`)
    for (const place of filesOfFolder(box)) fs.chmodSync(place, 0o755)
    assertUninstalled(box, {runlevel: '1'})
    nothingLost(box, folder, [...FETCH_FILES, ...OWN_FILES, 'held recording'])
  }
})

test('other files in the folder with Fetch recordings don\'t stop "delete", and a recording there does', () => {
  const box = makeBox()
  write(box.root, `${RECORDINGS}/Imported/Show.edl`, '1 2 0')
  write(box.root, `${RECORDINGS}/Imported/pictures/small one.jpg`, 'x')
  requestOk(box, 'b')
  assert.equal(boot(box).status, 0)
  assertUninstalled(box, {runlevel: '1'})
  nothingLost(box, 'other files', FETCH_FILES)
  const other = makeBox()
  write(other.root, `${RECORDINGS}/Imported/deeper/Late.ts`, 'late recording')
  requestOk(other, 'b')
  finish(other)
  nothingLost(other, 'a recording deeper down', [...FETCH_FILES, 'late recording'])
})

test('a folder with recordings never goes inside another one', () => {
  for (const hasFile of [false, true]) {
    const box = makeBox()
    requestOk(box, 'a')
    boot(box, {UNINSTALL_STOP_AFTER: 'fetch'})
    const [, id] = /^id\t(\d+)$/m.exec(read(box, 'root/freetvbox/uninstall/plan'))
    const target = `tmp/sda1/freetvbox-kept/${id}/recordings`
    fs.mkdirSync(at(box, target), {recursive: true})
    if (hasFile) write(box.root, `${target}/There.ts`, 'there before')
    const {status} = box.sh(['run'])
    assert.equal(status, hasFile ? 1 : 0)
    assert.equal(fs.existsSync(at(box, `${target}/recordings`)), false)
    nothingLost(box, target)
  }
})

test('a set whose files all came back is forgotten, also with empty folders in folders', () => {
  const box = makeBox()
  const set = 'tmp/sda1/freetvbox-kept/20261201000000'
  fs.mkdirSync(at(box, `${set}/recordings/Series/Season 1`), {recursive: true})
  fs.mkdirSync(at(box, `${set}/games/saves`), {recursive: true})
  write(box.root, `${set}/games/saves/left.sav`, 'left save')
  assert.notEqual(box.sh(['forget', '20261201000000', '--brought-back']).status, 0)
  assert.equal(read(box, `${set}/games/saves/left.sav`), 'left save')
  fs.rmSync(at(box, `${set}/games/saves/left.sav`))
  const {status, stdout} = box.sh(['forget', '20261201000000', '--brought-back'])
  assert.deepEqual([status, stdout.trim()], [0, 'FORGOTTEN'])
  assert.equal(fs.existsSync(at(box, set)), false)
})

test('a file of Fetch that turns up at the last moment is never written over', () => {
  const box = makeBox()
  requestOk(box, 'b')
  const mv = spawnSync('sh', ['-c', 'command -v mv'], {encoding: 'utf8'}).stdout.trim()
  writeTool(box.tools, 'mv', `for last; do :; done
case "$last" in *PVR/record54.mpg) [ -e "$last" ] || printf 'late file of Fetch' > "$last" ;; esac
exec ${mv} "$@"`)
  for (let tries = 0; tries < 4 && isWaiting(box); tries += 1) boot(box)
  assert.equal(read(box, 'tmp/sda1/PVR/record54.mpg'), 'late file of Fetch')
  assert.equal(read(box, `${RECORDINGS}/Imported/${IMPORTED_NAME}`), 'fetch video 54')
})

test('a kept set that can\'t be read is not deleted, asked for or as used up', () => {
  const box = makeBox()
  requestOk(box, 'a')
  boot(box, {UNINSTALL_STOP_AFTER: 'keep'})
  const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
  const recordings = withoutRead(`tmp/sda1/freetvbox-kept/${id}/recordings`)
  recordings.away(box)
  const list = box.sh(['kept']).stdout
  const answers = [['--brought-back'], ['--everything'], []].map((more) => box.sh(['forget', id, ...more]).stdout)
  recordings.back(box)
  assert.match(list, new RegExp(`^set ${id} `, 'm'))
  answers.forEach((answer) => assert.match(answer, /^REFUSED /))
  nothingLost(box, 'forget', OWN_FILES)
})

test('a trial never takes a folder that can\'t be read for one that isn\'t there', () => {
  const box = makeBox()
  const ask = () => spawnSync('sh', ['-c', existingCommand({root: box.root})], {encoding: 'utf8', env: box.environment})
    .stdout.trim().split('\n').filter(Boolean)
  assert.deepEqual(ask(), [])
  const drive = withoutRead('tmp/sda1')
  drive.away(box)
  const unread = ask()
  drive.back(box)
  assert.deepEqual(unread, [])
  fs.rmSync(at(box, DATA), {recursive: true})
  assert.deepEqual(ask(), ['NO_DATA'])
  fs.rmSync(at(box, 'root/freetvbox'), {recursive: true})
  assert.deepEqual(ask(), ['NO_DATA', 'NO_HOME'])
})
})

const unreadOnce = (box) => {
  const fault = withoutRead('tmp/sda1/PVR', 0o300)
  fault.away(box)
  assert.equal(box.sh(['request', 'a']).status, 5)
  requestOk(box, 'a')
  assert.equal(boot(box).status, 0)
  fault.back(box)
}

const HELD_JSON = JSON.stringify({hostPath: `/${DATA}/alpine/recordings/Imported/Harbour Street - S01E02.ts`, conf: {}})

test('a held Fetch recording is kept under its name, comes back, and its set is then forgotten', () => {
  for (const isHoldUnread of [false, true]) {
    const box = makeBox()
    const hold = `${DATA}/fetch-relink-hold`
    write(box.root, `${hold}/held-1`, 'held recording')
    write(box.root, `${hold}/held-1.json`, HELD_JSON)
    write(box.root, `${hold}/held-2`, 'held with no note')
    if (isHoldUnread) fs.chmodSync(at(box, hold), 0o300)
    unreadOnce(box)
    filesOfFolder(box)
    const [id] = fs.readdirSync(at(box, 'tmp/sda1/freetvbox-kept'))
    reinstall(box)
    assert.match(box.sh(['kept']).stdout, /recordings=4 /, `${isHoldUnread}`)
    const back = box.sh(['bring-back', id])
    assert.equal(back.status, 0, back.stdout)
    assert.equal(read(box, `${RECORDINGS}/Imported/Harbour Street - S01E02.ts`), 'held recording')
    assert.equal(read(box, `${RECORDINGS}/Imported/Fetch recording held-2.ts`), 'held with no note')
    assert.equal(box.sh(['entries-done', id]).status, 0)
    assert.equal(box.sh(['bring-back-games', id]).status, 0)
    assert.equal(box.sh(['forget', id, '--brought-back']).stdout.trim(), 'FORGOTTEN')
    nothingLost(box, 'held', [...FETCH_FILES, ...OWN_FILES, 'held recording', 'held with no note'])
  }
})

test('an install on what a third stop left keeps each file, and shows Fetch recordings that went back', async () => {
  const box = makeBox()
  assert.equal(box.sh(['request', 'a'], NEVER).status, 0)
  const plan = at(box, 'root/freetvbox/uninstall/plan')
  fs.writeFileSync(plan, fs.readFileSync(plan, 'utf8').replace(/(PVR\/record54\.mpg\t)\d+/, '$1999'))
  for (const status of [1, 1, 0]) assert.equal(box.sh(['run'], NEVER).status, status)
  assert.equal(fs.existsSync(at(box, 'root/freetvbox')), false)
  nothingLost(box, 'third stop')
  const {stdout} = spawnSync('sh', ['-c', existingCommand({root: box.root})], {encoding: 'utf8', env: box.environment})
  assert.deepEqual(stdout.trim().split('\n'), ['NO_HOME'])
  const calls = []
  const client = {call: async (name, body) => {
    calls.push([name, body])
    return {entries: name.startsWith('dvr/entry/grid_failed') || name.startsWith('dvr/entry/grid_removed')
      ? [{comment: 'fetch-import 777 record54', filename: `/recordings/Imported/${IMPORTED_NAME}`}] : []}
  }}
  const shell = {run: async (command) => {
    const {status, stdout: output} = spawnSync('sh', ['-c', command.replaceAll('/tmp/sda1', at(box, 'tmp/sda1'))],
      {encoding: 'utf8', env: box.environment})
    return {code: status, output}
  }}
  const [result] = await importRecordings({shell, client, context: {index: {channels: [], serviceBySid: new Map(),
    sidByLcn: new Map()}, uriPrefixes: new Map()},
  plan: [{record: 'record54', diskId: '777', title: 'Show', fileName: IMPORTED_NAME, start: 1, stop: 2}]})
  assert.equal(result.outcome, 'imported', JSON.stringify(result))
  assert.ok(calls.some(([name]) => name === 'dvr/entry/create'))
  nothingLost(box, 'after the import')
})

const withFaultAt = (stuck, at_, fault) => {
  let count = 0
  return {...stuck.shell, run: async (...args) => {
    count += 1
    if (count !== at_) return stuck.shell.run(...args)
    fault.away(stuck.box)
    try {
      return await stuck.shell.run(...args)
    } finally {
      fault.back(stuck.box)
    }
  }, count: () => count}
}

const goBackUntilDone = async (stuck, tries = 5) => {
  for (let left = tries; left > 0; left -= 1) {
    const error = await goBack(stuck).then(() => null, (caught) => caught)
    if (!error) return
    if (left === 1) throw error
  }
}

const untilRestart = async ({box}) => {
  for (let tries = 0; tries < 600 && box.reboots() === 0; tries += 1) await new Promise((done) => setTimeout(done, 100))
}

describe('going back to Fetch', {concurrency: 4}, () => {
for (const name of ['the Freetvbox folder can\'t be read', 'the alpine folder can\'t be read']) {
  test(`${name} during one command, at each command in turn: nothing is lost`, onlyInBoxShell, async () => {
    let commands = Infinity
    for (let index = 1; index <= commands; index += 1) {
      const stuck = stuckBox()
      const shell = withFaultAt(stuck, index, DRIVE_FAULTS[name])
      await goBack({...stuck, shell}).catch(() => {})
      nothingLost(stuck.box, `${name} at command ${index}`)
      if (index > shell.count()) commands = shell.count()
      if (!stuck.box.reboots()) await goBackUntilDone(stuck).catch((error) => {
        if (stuck.box.reboots() === 0) throw error
      })
      await untilRestart(stuck)
      nothingLost(stuck.box, `${name} at command ${index}, at the end`)
      assert.equal(envOf(stuck.box.p1).RUNLEVEL, '1', `command ${index}`)
      fs.rmSync(stuck.box.root, {recursive: true, force: true})
    }
    assert.ok(commands > 8, `${commands} commands`)
  })
}

test('a file that can\'t be deleted stops two tries, and the third one goes back to Fetch', onlyInBoxShell, async () => {
  const stuck = stuckBox()
  write(stuck.box.root, `${DATA}/stuck/file`, 'x')
  fs.chmodSync(at(stuck.box, `${DATA}/stuck`), 0o555)
  for (const time of ['first', 'second']) {
    await assert.rejects(goBack(stuck), ({message, advice}) => /couldn't be deleted/.test(message) &&
      /third stop/.test(advice), time)
    assert.equal(envOf(stuck.box.p1).RUNLEVEL, '4')
  }
  const result = await goBack(stuck)
  fs.chmodSync(at(stuck.box, `${DATA}/stuck`), 0o755)
  assert.deepEqual(result, {isRestarting: true, filesStay: true})
  await untilRestart(stuck)
  for (const copy of ['p1', 'p2']) {
    assert.deepEqual([envOf(stuck.box[copy]).MEMCONFIG, envOf(stuck.box[copy]).RUNLEVEL], [STOCK, '1'])
  }
  nothingLost(stuck.box, 'handed over')
})

const cutAt = ({level, step}) => {
  const stuck = stuckBox()
  assert.equal(stuck.box.sh(['request', level], NEVER).status, 0)
  if (step) assert.equal(stuck.box.sh(['run'], {...NEVER, UNINSTALL_STOP_AFTER: step}).status, STOPPED)
  return stuck
}

test('a Fetch recording that fails the size check leaves a way to Fetch, with every file kept', onlyInBoxShell, async () => {
  const stuck = cutAt({level: 'a', step: 'check'})
  const plan = at(stuck.box, 'root/freetvbox/uninstall/plan')
  fs.writeFileSync(plan, fs.readFileSync(plan, 'utf8').replace(/(PVR\/record54\.mpg\t)\d+/, '$1999'))
  for (const time of ['first', 'second']) await assert.rejects(goBack(stuck), /wrong size/, time)
  assert.deepEqual(await goBack(stuck), {isRestarting: true, filesStay: true})
  await untilRestart(stuck)
  assert.deepEqual([envOf(stuck.box.p1).MEMCONFIG, envOf(stuck.box.p2).RUNLEVEL], [STOCK, '1'])
  nothingLost(stuck.box, 'wrong size')
})

for (const folder of ['tmp/sda1/PVR', `${DATA}/alpine`, `${RECORDINGS}/Imported`]) {
  test(`an older box where ${folder} stays unreadable gets to Fetch in five tries at the most`, onlyInBoxShell, async () => {
    const stuck = stuckBox()
    const fault = withoutRead(folder)
    fault.away(stuck.box)
    await goBackUntilDone(stuck)
    await untilRestart(stuck)
    filesOfFolder(stuck.box)
    assert.equal(envOf(stuck.box.p1).RUNLEVEL, '1')
    nothingLost(stuck.box, folder)
  })
}

for (const [level, words] of [['c', 'that was to end in Service Mode'], ['b', 'that was to delete the recordings']]) {
  for (const step of [null, 'check', 'fetch', 'keep', ...(level === 'c' ? ['delete', 'trim', 'splash', 'boot-settings'] : [])]) {
    test(`an uninstall ${words}, cut ${step ? `after "${step}"` : 'before it started'}, ends in Fetch with everything kept`,
      onlyInBoxShell, async () => {
        const stuck = cutAt({level, step})
        await goBack(stuck)
        await untilRestart(stuck)
        assertUninstalled(stuck.box, {runlevel: '1'})
        nothingLost(stuck.box, `${level} after ${step}`)
      })
  }
}

test('the choice of Fetch holds when a cut run is finished by the uninstall command', onlyInBoxShell, async () => {
  for (const step of ['keep', 'splash', 'boot-settings']) {
    const stuck = cutAt({level: 'c', step: 'check'})
    assert.equal(stuck.box.sh(['back-to-fetch'], NEVER).status, 0)
    assert.equal(stuck.box.sh(['run'], {...NEVER, UNINSTALL_STOP_AFTER: step}).status, STOPPED)
    assert.match(stuck.box.sh(['status']).stdout, /^requested a \d+$/m)
    assert.equal((await remove(stuck, {finish: true})).level, 'a')
    await untilRestart(stuck)
    assertUninstalled(stuck.box, {runlevel: '1'})
    nothingLost(stuck.box, step)
  }
})
})

test('an uninstall that never starts on the box is told at once', async () => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'no-setsid-'))
  const log = path.join(folder, 'run.log')
  writeTool(folder, 'setsid', 'echo "setsid: not found" >&2; exit 127')
  const run = async (command) => {
    const {status, stdout} = spawnSync('sh', ['-c', command.replaceAll('/tmp/freetvbox-uninstall-run.log', log)
      .replaceAll('/proc/', `${folder}/proc/`)],
      {encoding: 'utf8', env: {...process.env, PATH: `${folder}:${process.env.PATH}`, FREETVBOX_TICK: '0.1'}})
    return {code: status, output: stdout}
  }
  const startedAt = Date.now()
  const {code, output} = await startAndFollow({shell: {run}, command: 'true', onStage: () => {}, limitMs: 20000})
  assert.equal(code, 'not-started')
  assert.match(output, /setsid: not found/)
  assert.ok(Date.now() - startedAt < 15000)
})
