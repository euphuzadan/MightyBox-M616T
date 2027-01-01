import '../only-in-container.mjs'
import {after, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFile, execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import {setTimeout as wait} from 'node:timers/promises'
import {clearFetchFiles, readFetchFiles} from '../../../src/clear-fetch.js'
import {WORK_DIR} from '../../../src/clear-fetch-script.js'
import {fillDrive, OLD_FILES, OLD_RECORDINGS, quietUi, SET_ASIDE} from '../../clear-fixtures.js'
import {treeHashes} from '../../uninstall-fixtures.js'

const IMAGE = `/var/tmp/clear-${os.hostname()}.img`
const DRIVE = '/tmp/sda1'
const PVR = `${DRIVE}/PVR`
const VIDEO_BYTES = 4 * 1024 ** 2
const TOTAL = OLD_RECORDINGS + SET_ASIDE
const BOX_PATH = '/box:/usr/sbin:/usr/bin:/sbin:/bin'
const FAST = {pollMs: 100, typed: 'delete'}

const tool = (command) => execFileSync('/bin/dash', ['-c', command],
  {encoding: 'utf8', env: {PATH: '/usr/sbin:/usr/bin:/sbin:/bin'}}).trim()
const mountDrive = () => tool(`mkdir -p ${DRIVE} && mount -t xfs -o loop ${IMAGE} ${DRIVE}`)
const mountLine = () => fs.readFileSync('/proc/mounts', 'utf8').split('\n')
  .filter((line) => line.includes(DRIVE))
const unmount = () => mountLine().forEach(() => tool(`tries=0; until umount ${DRIVE}; do
  tries=$((tries + 1)); [ $tries -lt 100 ] || exit 1; sleep 0.1; done`))
const freeBytes = () => {
  const {bavail, bsize} = fs.statfsSync(DRIVE)
  return bavail * bsize
}
const treeOf = () => treeHashes(DRIVE)
const withoutOld = (tree) => Object.fromEntries(Object.entries(tree)
  .filter(([name]) => !OLD_FILES.includes(`tmp/sda1/${name}`)))
const oldLeft = () => OLD_FILES.filter((file) => fs.existsSync(`/${file}`))

const shellOf = ({answer = (reply) => reply} = {}) => ({
  run: (command) => new Promise((resolve) => {
    execFile('/bin/sh', ['-c', command], {encoding: 'utf8', env: {PATH: BOX_PATH}},
      (error, stdout) => resolve(answer({code: error?.code ?? 0, output: stdout.trim()}, command)))
  }),
  upload: async ({data, path}) => {
    fs.writeFileSync(`${path}.part`, data)
    fs.renameSync(`${path}.part`, path)
  }
})

const waitFor = async (check) => {
  for (let tries = 0; tries < 200; tries++) {
    if (check()) return
    await wait(50)
  }
  assert.fail('It took too long.')
}

const progressLines = () => fs.existsSync(`${WORK_DIR}/log`)
  ? fs.readFileSync(`${WORK_DIR}/log`, 'utf8').split('\n').filter((line) => line.startsWith('DELETED')).length : 0

beforeEach(() => {
  unmount()
  fs.rmSync(WORK_DIR, {recursive: true, force: true})
  fs.rmSync('/root/freetvbox', {recursive: true, force: true})
  tool(`rm -f ${IMAGE}; truncate -s 400M ${IMAGE}; mkfs.xfs -q ${IMAGE}`)
  mountDrive()
  fillDrive({root: '/', videoBytes: VIDEO_BYTES})
  tool('sync')
})

after(unmount)

test('only the old Fetch files go, and every other byte and the mount stay', async () => {
  const before = treeOf()
  const mounts = mountLine()
  const free = freeBytes()
  const ui = quietUi()
  const result = await clearFetchFiles({shell: shellOf(), ui, ...FAST})
  assert.deepEqual(oldLeft(), [])
  assert.deepEqual(treeOf(), withoutOld(before))
  assert.deepEqual(mountLine(), mounts)
  assert.equal(result.recordings, TOTAL)
  assert.ok(Math.abs(freeBytes() - free - result.bytes) < 1024 ** 2)
  assert.ok(Math.abs(result.freeKb * 1024 - freeBytes()) < 1024 ** 2)
  assert.ok(ui.seen.progress.length > 1)
  assert.equal(fs.existsSync(WORK_DIR), false)
  assert.equal((await readFetchFiles({shell: shellOf()})).files, 0)
})

test('a dry run and a wrong word change nothing', async () => {
  const before = treeOf()
  const ui = quietUi()
  assert.deepEqual(await clearFetchFiles({shell: shellOf(), ui, dryRun: true}), {dryRun: true})
  assert.deepEqual(await clearFetchFiles({shell: shellOf(), ui}), {cancelled: true})
  await assert.rejects(clearFetchFiles({shell: shellOf(), ui, typed: 'yes'}), /wasn't typed/)
  assert.deepEqual(treeOf(), before)
  assert.equal(ui.seen.asked.length, 1)
})

test('links are never followed and never deleted', async () => {
  const mine = `${DRIVE}/freetvbox/alpine/recordings`
  fs.symlinkSync(`${mine}/Mine.ts`, `${PVR}/record800.mpg`)
  fs.renameSync(`${PVR}/fetch-originals`, `${DRIVE}/elsewhere`)
  fs.symlinkSync('../elsewhere', `${PVR}/fetch-originals`)
  const before = treeOf()
  await clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST})
  assert.deepEqual(treeOf(), withoutOld(before))
  assert.ok(fs.lstatSync(`${PVR}/record800.mpg`).isSymbolicLink())
})

test('a Fetch folder that is a link stops the run', async () => {
  fs.renameSync(PVR, `${DRIVE}/elsewhere`)
  fs.symlinkSync('freetvbox/alpine/recordings', PVR)
  const before = treeOf()
  await assert.rejects(clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST}), {code: 'clear-link'})
  assert.deepEqual(treeOf(), before)
})

test('a drive that is not mounted stays not mounted', async () => {
  unmount()
  await assert.rejects(clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST}), {code: 'clear-not-mounted'})
  assert.deepEqual(mountLine(), [])
})

test('the box goes on without the connection, and the same run sees the end', async () => {
  const lost = {count: 0}
  const answer = (reply, command) => {
    if (!command.startsWith('tail') || lost.count >= 10) return reply
    lost.count += 1
    return {code: 255, output: '', error: new Error('lost')}
  }
  const before = treeOf()
  await clearFetchFiles({shell: shellOf({answer}), ui: quietUi(), ...FAST})
  assert.equal(lost.count, 10)
  assert.deepEqual(treeOf(), withoutOld(before))
})

test('a lost connection stops the installer, and the next run follows the one on the box', async () => {
  const before = treeOf()
  const answer = (reply, command) => command.startsWith('tail') ? {code: 255, output: ''} : reply
  await assert.rejects(clearFetchFiles({shell: shellOf({answer}), ui: quietUi(), ...FAST, lostMs: 0}),
    {code: 'clear-lost'})
  await waitFor(() => progressLines() > 0)
  const pid = fs.readFileSync(`${WORK_DIR}/pid`, 'utf8')
  assert.ok(oldLeft().length > 0)
  const again = clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST})
  await wait(300)
  assert.equal(fs.readFileSync(`${WORK_DIR}/pid`, 'utf8'), pid)
  await again
  assert.deepEqual(treeOf(), withoutOld(before))
})

test('after a power cut the drive is whole, and the next run deletes the rest', async () => {
  const before = treeOf()
  const cut = clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST})
  const stopped = assert.rejects(cut, (error) => ['clear-ended', 'clear-not-deleted'].includes(error.code))
  await waitFor(() => progressLines() > 0)
  process.kill(Number(fs.readFileSync(`${WORK_DIR}/pid`, 'utf8')), 'SIGKILL')
  tool(`xfs_io -x -c "shutdown -f" ${DRIVE}`)
  await stopped
  fs.rmSync(WORK_DIR, {recursive: true, force: true})
  unmount()
  mountDrive()
  assert.ok(oldLeft().length > 0)
  assert.deepEqual(withoutOld(treeOf()), withoutOld(before))
  const {recordings} = await readFetchFiles({shell: shellOf()})
  assert.ok(recordings > 0)
  await clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST})
  assert.deepEqual(treeOf(), withoutOld(before))
})

test('a recording that runs at the same time is whole', async () => {
  const file = `${DRIVE}/freetvbox/alpine/recordings/Now.ts`
  const state = {parts: 0, longestMs: 0, isOver: false}
  const record = async () => {
    const out = fs.openSync(file, 'w')
    while (!state.isOver) {
      const started = Date.now()
      fs.writeSync(out, Buffer.alloc(200000, state.parts % 251))
      fs.fdatasyncSync(out)
      state.longestMs = Math.max(state.longestMs, Date.now() - started)
      state.parts += 1
      await wait(100)
    }
    fs.closeSync(out)
  }
  const running = record()
  await clearFetchFiles({shell: shellOf(), ui: quietUi(), ...FAST})
  state.isOver = true
  await running
  const saved = fs.readFileSync(file)
  assert.equal(saved.length, state.parts * 200000)
  assert.ok(Array.from({length: state.parts}, (_, part) => saved[part * 200000] === part % 251).every(Boolean))
  assert.ok(state.longestMs < 1000, `a write took ${state.longestMs} ms`)
})
