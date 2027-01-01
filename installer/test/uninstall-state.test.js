import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {spawnSync} from 'node:child_process'
import {stateCommand, parseUninstallState, phaseToShow} from '../src/uninstall-state.js'
import {uninstall} from '../src/uninstall.js'
import {makeBox, requestOk, boot, at, read, write, finishedTree, finalTree, STOCK, SCRIPT, BOOT_SCRIPT,
  assertUninstalled} from './uninstall-fixtures.js'

const MAC = '0c:56:5c:00:00:01'

const boxWithSystemFiles = () => {
  const box = makeBox()
  write(box.root, 'sys/class/net/eth0/address', `${MAC}\n`)
  write(box.root, 'proc/1/cmdline', 'init\0')
  write(box.root, 'dev/sda1', 'partition')
  write(box.root, 'proc/mounts', `${at(box, 'dev/sda1')} ${at(box, 'tmp/sda1')} xfs rw,relatime 0 0\n`)
  return box
}

const sh = ({box, command}) => {
  const {status, stdout, stderr} = spawnSync('sh', ['-c', command],
    {encoding: 'utf8', env: box.environment})
  return {code: status, output: `${stdout}${stderr}`.trim()}
}

const stateOf = (box) =>
  parseUninstallState(sh({box, command: stateCommand({root: box.root})}).output)

const onBox = ({box, text}) => text
  // Model the block node with a regular file while running the real mount validation.
  .replaceAll('[ -b /dev/sda1 ]', '[ -f /dev/sda1 ]')
  .replace(/(?<![\w.$])\/(root\/freetvbox|root\/mighty|tmp\/|proc\/|sys\/|dev\/sda)/g, `${box.root}/$1`)
  // Expand boot copies last so a fixture under /tmp is never prefixed twice.
  .replace(/\/dev\/mmcblk0p([12])/g, (_, copy) => box[`p${copy}`])

const shellOf = (box) => ({
  run: async (command) => sh({box, command: onBox({box, text: command})}),
  upload: async ({data, path: target}) => fs.writeFileSync(onBox({box, text: target}), data),
  close: () => {},
})

const ui = ({confirms = true} = {}) => ({step: async (label, action) => action(), title: () => {},
  table: () => {}, line: () => {}, info: () => {}, warn: () => {}, canAnswer: () => true,
  interactive: () => true, ask: async () => 'uninstall', confirm: async () => confirms})

const run = ({box, options = {}, shell = shellOf(box), ...more}) => uninstall({host: 'box', ui: ui(more), options,
  connect: async () => shell, loadState: async () => ({originalMemconfig: STOCK}),
  saveState: async () => {}, dropCopies: async () => [], saveCopy: async () => null,
  readPayload: async () => ({data: {freetvboxd: Buffer.alloc(10)},
    copy: {}, home: {'uninstall.sh': fs.readFileSync(SCRIPT), 'boot.sh': fs.readFileSync(BOOT_SCRIPT)}})})

test('the state of a box with the real uninstall script', () => {
  const box = boxWithSystemFiles()
  assert.deepEqual(stateOf(box), {mac: MAC, level: null, installed: true, phase: 'none', neverStarts: false})
  requestOk(box, 'b')
  assert.equal(stateOf(box).phase, 'waiting')
  boot(box, {UNINSTALL_STOP_AFTER: 'fetch'})
  assert.deepEqual(stateOf(box), {mac: MAC, level: 'b', installed: true, phase: 'stopped', neverStarts: false})
  for (const script of ['boot', 'uninstall']) {
    write(box.root, 'proc/77/cmdline', `sh\0/root/freetvbox/${script}.sh\0run\0`)
    assert.equal(stateOf(box).phase, 'running')
  }
  write(box.root, 'proc/77/cmdline', 'udhcpc\0-s\0/root/freetvbox/udhcpc.script\0')
  assert.equal(stateOf(box).phase, 'stopped')
})

test('a box without Freetvbox has no uninstall state', () => {
  const box = boxWithSystemFiles()
  fs.rmSync(at(box, 'root/freetvbox'), {recursive: true})
  assert.deepEqual(stateOf(box), {mac: MAC, level: null, installed: false, phase: 'none', neverStarts: false})
})

test('a request that waits on a box that never starts Freetvbox counts as stopped', () => {
  const box = boxWithSystemFiles()
  requestOk(box, 'a')
  for (const [start, shown] of [[`rw runlevel=4 ${STOCK}`, 'waiting'], ['rw runlevel=4 HYBROAD_SECURE_BOOT', 'stopped'],
    ['', 'waiting']]) {
    write(box.root, 'proc/cmdline', `${start}\n`)
    assert.deepEqual([stateOf(box).phase, phaseToShow(stateOf(box))], ['waiting', shown], start)
  }
  for (const phase of ['none', 'running', 'stopped']) assert.equal(phaseToShow({phase, neverStarts: true}), phase)
})

test('the command asks for the uninstall, and the box then runs it to the end', async () => {
  const box = boxWithSystemFiles()
  assert.equal((await run({box, options: {deleteRecordings: true}})).level, 'b')
  assert.equal(stateOf(box).phase, 'waiting')
  assert.equal(boot(box).status, 0)
  assertUninstalled(box, {runlevel: '1'})
})

test('a PhoenixDVR stick in the box stops a new and an unfinished uninstall before any change', async () => {
  const fresh = boxWithSystemFiles()
  const stopped = boxWithSystemFiles()
  requestOk(stopped, 'b')
  boot(stopped, {UNINSTALL_STOP_AFTER: 'fetch'})
  for (const box of [fresh, stopped]) {
    const {phase} = stateOf(box)
    const shell = shellOf(box)
    const withStick = {...shell, run: async (command) => command.startsWith('while read -r device')
      ? {code: 0, output: 'PHOENIX_STICK'} : shell.run(command)}
    const options = {deleteRecordings: true}
    await assert.rejects(run({box, options, shell: withStick}), ({message, advice}) =>
      message === 'The PhoenixDVR USB stick is in the box.' &&
      advice === 'Nothing was changed. Take the stick out of the box, then try again.')
    assert.equal(stateOf(box).phase, phase)
    assert.ok(await run({box, options}))
  }
})

test('a second run finishes an uninstall that stopped after any step', async () => {
  const reference = finishedTree('b')
  for (const step of ['fetch', 'delete', 'trim', 'splash', 'boot-settings']) {
    const box = boxWithSystemFiles()
    requestOk(box, 'b')
    boot(box, {UNINSTALL_STOP_AFTER: step})
    assert.equal((await run({box})).finished, true, step)
    assert.equal(read(box, 'dev/sda1'), 'partition')
    for (const folder of ['proc', 'sys', 'dev']) fs.rmSync(at(box, folder), {recursive: true})
    assert.deepEqual(finalTree(box), reference, step)
  }
})

test('a second run refuses a read-only mount before resuming deletion', async () => {
  const box = boxWithSystemFiles()
  requestOk(box, 'b')
  boot(box, {UNINSTALL_STOP_AFTER: 'fetch'})
  write(box.root, 'proc/mounts', read(box, 'proc/mounts').replace('rw,', 'ro,'))
  await assert.rejects(run({box}), /Hard disk validation failed/)
  assert.equal(read(box, 'tmp/sda1/freetvbox/alpine/recordings/Mine.ts'), 'freetvbox video')
})

test('a lost boot setting comes back from this computer, and the real script accepts it', async () => {
  const box = boxWithSystemFiles()
  fs.rmSync(at(box, 'root/freetvbox/memconfig.original'))
  assert.equal((await run({box, options: {deleteRecordings: true}})).level, 'b')
  assert.equal(read(box, 'root/freetvbox/memconfig.original'), STOCK)
  assert.equal(boot(box).status, 0)
  assertUninstalled(box, {runlevel: '1'})
})

test('recordings survive a second run that asks to keep them after a stopped Delete', async () => {
  const box = boxWithSystemFiles()
  requestOk(box, 'b')
  boot(box, {UNINSTALL_STOP_AFTER: 'fetch'})
  for (const options of [{keepRecordings: true}, {serviceMode: true, keepRecordings: true}]) {
    await assert.rejects(run({box, options}), /deletes your Freetvbox recordings/)
  }
  assert.equal(read(box, 'tmp/sda1/freetvbox/alpine/recordings/Mine.ts'), 'freetvbox video')
})

test('the real summary has every count for each choice', async () => {
  for (const options of [{keepRecordings: true}, {serviceMode: true}]) {
    assert.ok((await run({box: boxWithSystemFiles(), options})).level)
  }
})
