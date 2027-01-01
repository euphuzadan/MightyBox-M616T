import '../only-in-container.mjs'
import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFile, execFileSync, spawn} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {DatabaseSync} from 'node:sqlite'
import {setTimeout as wait} from 'node:timers/promises'
import {COPY_WORK_DIR} from '../../../src/fetch-copy-script.js'
import {FULL_DISK, SNAPSHOT_DIR, UNWRITABLE_DRIVE, WEBSQL_FILE, readFetchSources, snapshotFetchData}
  from '../../../src/fetch-sources.js'
import {readOrTell} from '../../../src/readable-files.js'
import {openShell} from '../../../src/telnet.js'
import {treeHashes} from '../../uninstall-fixtures.js'

const DRIVE = '/tmp/sda1'
const FETCH = `${DRIVE}/chrome_config`
const SECTORS = 819200
const NAME = `fetch-file-${os.hostname()}`
const BOX_PATH = '/box:/usr/sbin:/usr/bin:/sbin:/bin'
const DATABASE_NAME = 'databases/https_mw.fetchtv.com.au_0/1'
const ROW = 'INSERT INTO recordings(id,meta_data) VALUES ("1","{""diskId"":12,""name"":""From the dump""}");'

const tool = (command) => execFileSync('/bin/dash', ['-c', command],
  {encoding: 'utf8', env: {PATH: '/usr/sbin:/usr/bin:/sbin:/bin'}}).trim()

const PORT = 2323
const SHORT = {file: 5, reads: 12, writes: 20, pulse: 3}
let telnetd

const shell = {
  run: (command) => new Promise((resolve) => {
    execFile('/bin/sh', ['-c', `${command}`], {encoding: 'utf8', env: {PATH: BOX_PATH}},
      (error, stdout) => resolve({code: error?.code ?? 0, output: stdout.trim()}))
  }),
  upload: async ({data, path: file}) => fs.writeFileSync(file, data),
  download: async (file) => execFileSync('/box/cat', [file], {maxBuffer: 2 ** 28}),
}

let made = 0
const makeDrive = (folder) => {
  const which = ++made
  const image = `/var/tmp/${NAME}-${which}.img`
  tool(`rm -f ${image}; truncate -s ${SECTORS * 512} ${image}; mkfs.xfs -q ${image}`)
  const loop = tool(`losetup --show -f ${image}`)
  const drive = {name: `${NAME}-${which}`, image, loop, folder, node: `/dev/${NAME}-${which}`}
  tool(`dmsetup --noudevsync create ${drive.name} --table "0 ${SECTORS} linear ${loop} 0"`)
  const number = tool(`dmsetup info -c --noheadings --separator ' ' -o major,minor ${drive.name}`)
  tool(`rm -f ${drive.node}; mknod ${drive.node} b ${number}; mkdir -p ${folder}; mount -t xfs ${drive.node} ${folder}`)
  return drive
}

const loadTable = ({name}, table) => {
  fs.writeFileSync(`/var/tmp/${name}.table`, `${table.join('\n')}\n`)
  tool(`dmsetup --noudevsync suspend --nolockfs --noflush ${name}
    dmsetup --noudevsync reload ${name} /var/tmp/${name}.table
    dmsetup --noudevsync resume ${name}`)
}

const hang = ({name}) => tool(`dmsetup --noudevsync suspend --nolockfs --noflush ${name}`)

const resume = ({name}) => tool(`dmsetup --noudevsync resume ${name}`)

const forget = () => tool('sync; echo 3 > /proc/sys/vm/drop_caches')

const breakSectorOf = (drive, file, block = 8) => {
  forget()
  const [, start, end] = /^\s*0: \[\d+\.\.\d+\]: (\d+)\.\.(\d+)/m.exec(tool(`xfs_bmap ${file}`))
  breakSectorAt(drive, Number(start) + Math.min(block * 8, Number(end) - Number(start) - 7))
}

const breakSectorAt = (drive, bad) => {
  forget()
  loadTable(drive, [`0 ${bad} linear ${drive.loop} 0`, `${bad} 8 error`,
    `${bad + 8} ${SECTORS - bad - 8} linear ${drive.loop} ${bad + 8}`])
  forget()
}

const heal = (drive) => loadTable(drive, [`0 ${SECTORS} linear ${drive.loop} 0`])

let drives = []
const removeDrives = () => {
  for (const drive of [...drives].reverse()) {
    tool(`tries=0; until ! grep -q " ${drive.folder} " /proc/mounts || umount ${drive.folder} 2> /dev/null; do
      tries=$((tries + 1)); [ $tries -lt 100 ] || exit 1; sleep 0.1; done
      dmsetup --noudevsync remove --deferred ${drive.name}; losetup -d ${drive.loop}; rm -f ${drive.image} ${drive.node}`)
  }
  drives = []
}

const fill = () => {
  fs.mkdirSync(path.dirname(WEBSQL_FILE), {recursive: true})
  const database = new DatabaseSync(WEBSQL_FILE)
  database.exec('CREATE TABLE recordings (meta_data TEXT); CREATE TABLE filling (bytes BLOB)')
  database.prepare('INSERT INTO recordings VALUES (?)').run('{"diskId":7,"name":"From the database"}')
  database.prepare('INSERT INTO filling VALUES (?)').run(new Uint8Array(8 * 1024 ** 2).fill(7))
  database.close()
  fs.writeFileSync(`${FETCH}/fetch-user/databases/Databases.db`, 'list')
  fs.writeFileSync(`${DRIVE}/sql_backup_recordings.txt`, `${ROW}\n${' '.repeat(65536)}`)
  fs.writeFileSync(`${DRIVE}/dvb.txt`, '[]')
  fs.writeFileSync('/root/user_env.txt', '{"time_zone":"600","pin":"1234"}')
}

const originals = () => treeHashes(DRIVE, ['freetvbox'])
const partsLeft = () => tool(`find ${SNAPSHOT_DIR} -name '*.part' 2> /dev/null || :`)

before(async () => {
  fs.writeFileSync('/login.sh', `#!/bin/sh\nprintf 'M616T login: '\nread -r name\n` +
    `PATH=${BOX_PATH} PS1='# ' exec /bin/sh -i\n`, {mode: 0o755})
  telnetd = spawn('/box/busybox', ['telnetd', '-F', '-p', String(PORT), '-l', '/login.sh'], {stdio: 'inherit'})
  await wait(500)
})

beforeEach(() => {
  removeDrives()
  fs.rmSync(COPY_WORK_DIR, {recursive: true, force: true})
  drives = [makeDrive(DRIVE)]
})

after(() => {
  telnetd.kill()
  removeDrives()
})

test('a bad sector in the Fetch database leaves out that file only', async () => {
  fill()
  const before = originals()
  breakSectorOf(drives[0], WEBSQL_FILE)
  assert.throws(() => execFileSync('/box/cat', [WEBSQL_FILE], {stdio: 'pipe', maxBuffer: 2 ** 28}),
    /Input\/output error/)
  const result = await snapshotFetchData({shell})
  assert.deepEqual([result.saved, result.notCopied], [true, [DATABASE_NAME]])
  assert.equal(fs.readFileSync(`${SNAPSHOT_DIR}/not-copied`, 'utf8'), `${DATABASE_NAME}\n`)
  assert.deepEqual(fs.readdirSync(SNAPSHOT_DIR).sort(),
    ['databases', 'dvb.txt', 'not-copied', 'proven', 'sql_backup_recordings.txt', 'taken', 'user_env.txt'])
  assert.equal(fs.readFileSync(`${SNAPSHOT_DIR}/databases/Databases.db`, 'utf8'), 'list')
  assert.equal(partsLeft(), '')
  const sources = await readFetchSources({shell})
  assert.deepEqual([sources.source, sources.isUnread, sources.recordings[0].name], ['dumps', false, 'From the dump'])
  heal(drives[0])
  forget()
  assert.deepEqual(originals(), before)
  assert.equal((await readFetchSources({shell})).source, 'websql')
  assert.equal((await snapshotFetchData({shell})).saved, false)
})

test('a folder with a bad sector leaves out that folder only', async () => {
  fill()
  const folder = `${FETCH}/fetch-user/databases`
  for (let number = 100; number < 300; number++) {
    fs.mkdirSync(`${folder}/${number}`)
    fs.writeFileSync(`${folder}/${number}/1`, String(number))
  }
  forget()
  const inode = fs.statSync(`${folder}/250`).ino
  const sector = Number(/\((\d+)\)/.exec(tool(`xfs_db -r -c 'convert inode ${inode} daddr' ${drives[0].node}`))[1])
  breakSectorAt(drives[0], Math.floor(sector / 8) * 8)
  const {saved, notCopied} = await snapshotFetchData({shell})
  console.log(notCopied)
  assert.equal(saved, true)
  assert.ok(notCopied.includes('databases/250'))
  assert.ok(notCopied.length < 100 && notCopied.every((name) => /^databases\/\d+(\/1)?$/.test(name)))
  assert.deepEqual(fs.readFileSync(`${SNAPSHOT_DIR}/${DATABASE_NAME}`), fs.readFileSync(WEBSQL_FILE))
})

test('a bad sector in the dump gives the copy, or tells that something is missing', async () => {
  fill()
  fs.rmSync(WEBSQL_FILE)
  breakSectorOf(drives[0], `${DRIVE}/sql_backup_recordings.txt`)
  assert.equal((await readFetchSources({shell})).isUnread, true)
  assert.deepEqual((await snapshotFetchData({shell})).notCopied, ['sql_backup_recordings.txt'])
})

const withStub = ({over, name, script}) => {
  fs.mkdirSync('/var/tmp/stubs', {recursive: true})
  for (const old of fs.readdirSync('/var/tmp/stubs')) fs.rmSync(`/var/tmp/stubs/${old}`)
  fs.writeFileSync(`/var/tmp/stubs/${name}`, `#!/bin/sh\n${script}\nexec /box/${name} "$@"\n`, {mode: 0o755})
  return {...over, run: (command, options) => over.run(command.startsWith('sh ')
    ? `PATH=/var/tmp/stubs:$PATH ${command}` : command, options)}
}

test('over telnet, a file that never answers is left out in time, and the rest is saved', async () => {
  fill()
  const telnet = await openShell({host: '127.0.0.1', port: PORT})
  const slow = withStub({over: telnet, name: 'cat', script: `case "$1" in */1) sleep 300 ;; esac`})
  const started = Date.now()
  const {isUnfinished, notCopied} = await snapshotFetchData({shell: slow, limits: SHORT})
  console.log(`slow file: ${((Date.now() - started) / 1000).toFixed(0)} s`)
  assert.deepEqual([isUnfinished, notCopied], [true, [DATABASE_NAME]])
  assert.equal(fs.readFileSync(`${SNAPSHOT_DIR}/databases/Databases.db`, 'utf8'), 'list')
  assert.ok(!fs.existsSync(`${SNAPSHOT_DIR}/taken`))
  assert.equal((await snapshotFetchData({shell: telnet})).saved, true)
  telnet.close()
})

test('a file that an earlier run proved stays after a bad sector in its original', async () => {
  fill()
  const slow = withStub({over: shell, name: 'cat', script: `case "$1" in */dvb.txt) sleep 300 ;; esac`})
  assert.equal((await snapshotFetchData({shell: slow, limits: SHORT})).isUnfinished, true)
  const good = treeHashes(`${SNAPSHOT_DIR}/databases`)
  breakSectorOf(drives[0], WEBSQL_FILE)
  const {saved, notCopied} = await snapshotFetchData({shell})
  assert.deepEqual([saved, notCopied], [true, []])
  assert.deepEqual(treeHashes(`${SNAPSHOT_DIR}/databases`), good)
  assert.equal((await readFetchSources({shell})).source, 'websql')
})

test('over telnet, a bad sector gives the same result', async () => {
  fill()
  breakSectorOf(drives[0], WEBSQL_FILE)
  const telnet = await openShell({host: '127.0.0.1', port: PORT})
  assert.deepEqual((await snapshotFetchData({shell: telnet})).notCopied, [DATABASE_NAME])
  assert.equal((await readFetchSources({shell: telnet})).recordings[0].name, 'From the dump')
  assert.deepEqual(await telnet.run(readOrTell([WEBSQL_FILE])), {code: 4, output: ''})
  telnet.close()
})

test('over telnet, a drive that is silent for a while leaves no finished copy, and the next run makes it', async () => {
  fill()
  forget()
  const telnet = await openShell({host: '127.0.0.1', port: PORT})
  hang(drives[0])
  setTimeout(() => resume(drives[0]), 14000)
  const started = Date.now()
  const first = await snapshotFetchData({shell: telnet, limits: SHORT})
  console.log(`silent for 14 s: ended after ${((Date.now() - started) / 1000).toFixed(0)} s`)
  assert.deepEqual([first.saved, first.isUnfinished], [false, true])
  assert.ok(!fs.existsSync(`${SNAPSHOT_DIR}/taken`))
  assert.deepEqual([(await snapshotFetchData({shell: telnet})).saved, partsLeft()], [true, ''])
  assert.deepEqual(treeHashes(`${SNAPSHOT_DIR}/databases`), treeHashes(`${FETCH}/fetch-user/databases`))
  telnet.close()
})

for (const isInMemory of [true, false]) {
  test(`over telnet, a drive that goes silent for good stops in time, files in memory: ${isInMemory}`, async () => {
    fill()
    if (!isInMemory) forget()
    const telnet = await openShell({host: '127.0.0.1', port: PORT})
    hang(drives[0])
    const started = Date.now()
    const error = await snapshotFetchData({shell: telnet, limits: SHORT}).catch((reason) => reason)
      .finally(() => resume(drives[0]))
    const seconds = (Date.now() - started) / 1000
    console.log(`silent for good, files in memory ${isInMemory}: ${seconds.toFixed(0)} s`)
    assert.equal(error.message, UNWRITABLE_DRIVE[0])
    assert.ok(seconds < 45)
    assert.equal((await telnet.run('echo ready')).output, 'ready')
    telnet.close()
  })
}

test('a write error in the data of the copy stops, and no finished copy stays', async () => {
  fill()
  fs.mkdirSync(SNAPSHOT_DIR, {recursive: true})
  forget()
  const used = [...tool(`for f in ${WEBSQL_FILE} ${DRIVE}/*.txt; do xfs_bmap $f; done`)
    .matchAll(/: (\d+)\.\.(\d+)$/gm)].map(([, , end]) => Number(end))
  const from = Math.ceil((Math.max(...used) + 8) / 8) * 8
  loadTable(drives[0], [`0 ${from} linear ${drives[0].loop} 0`, `${from} 8192 error`,
    `${from + 8192} ${SECTORS - from - 8192} linear ${drives[0].loop} ${from + 8192}`])
  await assert.rejects(snapshotFetchData({shell}), {message: UNWRITABLE_DRIVE[0]})
  assert.ok(!fs.existsSync(`${SNAPSHOT_DIR}/taken`))
})

test('a slow drive that still works is no drive that cannot be written to', async () => {
  fill()
  tool(`cat ${WEBSQL_FILE} ${DRIVE}/*.txt > /dev/null`)
  const writing = spawn('/bin/dash', ['-c', `while :; do echo x > ${DRIVE}/busy; /usr/bin/sync -d ${DRIVE}/busy; done`], {stdio: 'ignore'})
  const slowShell = withStub({over: shell, name: 'cp', script: 'sleep 30'})
  const result = await snapshotFetchData({shell: slowShell, limits: {file: 5, reads: 20, writes: 5, pulse: 2}})
    .finally(() => writing.kill())
  assert.deepEqual([result.saved, result.isUnfinished], [false, true])
})

test('a full drive stops with its own message and no finished copy', async () => {
  fill()
  assert.throws(() => execFileSync('/box/dd', ['if=/dev/zero', `of=${DRIVE}/filler`, 'bs=65536'], {stdio: 'pipe'}))
  tool(`dd if=/dev/zero of=${DRIVE}/filler2 bs=512 2> /dev/null || :; sync`)
  await assert.rejects(snapshotFetchData({shell}), {message: FULL_DISK[0]})
  assert.ok(!fs.existsSync(`${SNAPSHOT_DIR}/taken`))
  tool(`rm -f ${DRIVE}/filler ${DRIVE}/filler2 2> /dev/null || :; sync`)
  assert.equal((await snapshotFetchData({shell})).saved, true)
})

test('a read-only drive stops with what to do', async () => {
  fill()
  tool(`mount -o remount,ro ${DRIVE}`)
  await assert.rejects(snapshotFetchData({shell}), {message: UNWRITABLE_DRIVE[0]})
})

test('a drive that stops answering with errors stops the install, not every file as unread', async () => {
  fill()
  forget()
  loadTable(drives[0], [`0 ${SECTORS} error`])
  await assert.rejects(snapshotFetchData({shell, ui: {note: console.log}}), {message: UNWRITABLE_DRIVE[0]})
})
