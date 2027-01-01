import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {clearFetchFiles, parseRecordingSpace, readFetchFiles, recordingSpaceCommand}
  from '../src/clear-fetch.js'
import {clearScript, WORK_DIR} from '../src/clear-fetch-script.js'
import {bringInFirst, otherFetchLine, spaceWords} from '../src/clear-fetch-words.js'
import {CLEAR_FETCH_ADVICE, driveToSetUp} from '../src/install.js'
import {createUi} from '../src/ui.js'
import {fillDrive, OLD_FILES, OLD_RECORDINGS, OTHER_BYTES, quietUi} from './clear-fixtures.js'
import {at, boot, makeBox, read, requestOk, treeHashes, write} from './uninstall-fixtures.js'

const FAST = {pollMs: 1, typed: 'delete'}

const LOOK_AT_PROC = /grep -q freetvbox-clear "\/proc\/(\$\(cat [^)]+\))\/cmdline"/g

const shellOf = ({root}) => {
  const work = path.join(root, 'work')
  const onBox = (command) => command.replace(LOOK_AT_PROC, 'kill -0 $1').replaceAll(WORK_DIR, work).replaceAll('setsid ', '')
    .replaceAll('/tmp/sda1', `${root}/tmp/sda1`)
  return {
    run: async (command) => {
      const {status, stdout} = spawnSync('sh', ['-c', onBox(command)], {encoding: 'utf8'})
      return {code: status, output: stdout.trim()}
    },
    upload: async ({path: target}) => fs.writeFileSync(onBox(target), clearScript({root, work}))
  }
}

const showMounted = (root) => write(root, 'proc/mounts', `/dev/sda1 ${root}/tmp/sda1 xfs rw 0 0\n`)

const filledBox = () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'clear-fetch-'))
  fillDrive({root})
  showMounted(root)
  return root
}

const withoutOld = (tree) => Object.fromEntries(Object.entries(tree)
  .filter(([name]) => !OLD_FILES.includes(name)))

const drive = (root) => treeHashes(root, ['work'])

test('counts the recordings and their files, and leaves what an uninstall puts back', async () => {
  const root = filledBox()
  const before = drive(root)
  const found = await readFetchFiles({shell: shellOf({root})})
  assert.deepEqual([found.recordings, found.files], [14, OLD_FILES.length])
  assert.ok(found.staysBytes >= OTHER_BYTES && found.staysBytes < OTHER_BYTES * 2)
  assert.equal(found.bytes, OLD_FILES.reduce((sum, file) => sum + fs.statSync(path.join(root, file)).size, 0))
  assert.deepEqual(drive(root), before)
  await clearFetchFiles({shell: shellOf({root}), ui: quietUi(), ...FAST})
  assert.deepEqual(drive(root), withoutOld(before))
})

test('deletes by recording number, and the small files of a recording before its video', () => {
  const root = filledBox()
  const work = path.join(root, 'work')
  fs.mkdirSync(work, {recursive: true})
  fs.writeFileSync(path.join(work, 'run.sh'), clearScript({root, work}))
  const {stdout} = spawnSync('sh', [path.join(work, 'run.sh'), 'clear'], {encoding: 'utf8'})
  assert.match(stdout, /^DONE$/m)
  const files = fs.readFileSync(path.join(work, 'list'), 'utf8').split('\n')
    .map((line) => /record\d+[.](?:nav|mda|mpg)$/.exec(line)?.[0]).filter(Boolean)
  const numbered = Array.from({length: OLD_RECORDINGS}, (_, index) => `record${index + 1}`)
  assert.deepEqual(files.slice(0, OLD_RECORDINGS * 3),
    numbered.flatMap((name) => ['nav', 'mda', 'mpg'].map((kind) => `${name}.${kind}`)))
})

test('an imported file that no entry names keeps every small file that may belong to it', async () => {
  const root = filledBox()
  write(root, 'tmp/sda1/freetvbox/alpine/recordings/Imported/Half.ts', 'moved, but not saved')
  await clearFetchFiles({shell: shellOf({root}), ui: quietUi(), ...FAST})
  const kept = OLD_FILES.filter((file) => fs.existsSync(path.join(root, file)))
  assert.deepEqual(kept.map((file) => path.basename(file)),
    ['record60.mda', 'delete_record61.mda_1765000000', 'record99.mda', 'record99.nav'])
})

test('an uninstall after it still gives Fetch the recordings that are in Freetvbox', async () => {
  const box = makeBox()
  showMounted(box.root)
  await clearFetchFiles({shell: shellOf({root: box.root}), ui: quietUi(), ...FAST})
  assert.equal(fs.existsSync(at(box, 'tmp/sda1/PVR/record44.mpg')), false)
  assert.ok(fs.statSync(at(box, 'tmp/sda1/PVR')).isDirectory())
  requestOk(box, 'b')
  boot(box)
  assert.deepEqual(['mpg', 'mda', 'nav'].map((kind) => read(box, `tmp/sda1/PVR/record54.${kind}`)),
    ['fetch video 54', 'mda 54', 'nav 54'])
})

test('a box with an uninstall that waits, or without Freetvbox, is left alone', async () => {
  const root = filledBox()
  const run = () => clearFetchFiles({shell: shellOf({root}), ui: quietUi(), ...FAST})
  for (const note of ['requested', 'started']) {
    write(root, `root/freetvbox/uninstall/${note}`, 'b')
    const before = drive(root)
    await assert.rejects(run(), {code: 'clear-uninstalling'})
    assert.deepEqual(drive(root), before)
    fs.rmSync(path.join(root, 'root/freetvbox/uninstall'), {recursive: true})
  }
  fs.rmSync(path.join(root, 'root'), {recursive: true})
  await assert.rejects(run(), {code: 'clear-not-installed'})
})

test('--yes alone deletes nothing, and a cut connection is never an empty drive', async () => {
  const root = filledBox()
  const before = drive(root)
  const ui = {...quietUi(), ...Object.fromEntries(['ask', 'interactive']
    .map((name) => [name, createUi({assumeYes: true, quiet: true})[name]]))}
  await assert.rejects(clearFetchFiles({shell: shellOf({root}), ui, pollMs: 1}), {code: 'clear-needs-person'})
  assert.deepEqual(drive(root), before)
  const lost = {run: async () => ({code: 255, output: ''}), upload: async () => {}}
  await assert.rejects(readFetchFiles({shell: lost}), {code: 'clear-lost'})
  const empty = {...lost, run: async () => ({code: 0, output: ''})}
  await assert.rejects(readFetchFiles({shell: empty}), {code: 'clear-unknown'})
})

test('the sizes in a report have no titles, and an unknown size is not zero', () => {
  const root = filledBox()
  const command = recordingSpaceCommand({fetchFolder: `${root}/tmp/sda1/PVR`, ownFolder: `${root}/nothing`,
    otherFolders: [`${root}/tmp/sda1/hyhlshare`]})
  const {stdout} = spawnSync('sh', ['-c', command], {encoding: 'utf8'})
  assert.match(stdout, /^KB \d+\nKB -\nKB \d+\nFILES +\d+\n$/)
  const space = parseRecordingSpace(stdout)
  assert.deepEqual([space.freetvboxGb, space.fetchFiles], [null, OLD_FILES.length + 7])
  assert.deepEqual(parseRecordingSpace('KB 933232640\nKB 2097152\nKB 198180864\nKB -\nFILES 1681'),
    {fetchGb: 890, fetchFiles: 1681, freetvboxGb: 2, hyhlshareGb: 189, pvodGb: null})
  assert.deepEqual(parseRecordingSpace('Not read: x'), {fetchGb: null, fetchFiles: null, freetvboxGb: null,
    hyhlshareGb: null, pvodGb: null})
})

test('a full drive with Freetvbox and old Fetch recordings names the way to the space', async () => {
  const full = (isInstalled) => driveToSetUp({isInstalled, phoenix: null,
    storage: {reason: 'full', freeGb: 1, oldRecordings: 560}})
  await assert.rejects(full(true), {advice: CLEAR_FETCH_ADVICE})
  await assert.rejects(full(false), {advice: /Copy off any you want/})
})

test('the words for space and for recordings that can still come in', () => {
  assert.deepEqual([0, 0.5, 9.94, 890.4].map((gb) => spaceWords(gb * 1024 ** 3)),
    ['less than 0.1 GB', '0.5 GB', '9.9 GB', '890 GB'])
  assert.equal(bringInFirst(0), null)
  assert.equal(otherFetchLine({staysBytes: 12288}), null)
  assert.match(otherFetchLine({staysBytes: 189 * 1024 ** 3}), /189 GB\. They stay/)
  assert.match(bringInFirst(32), /^32 of these can still come/)
})
