import {after, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {backUpEnvironment} from '../src/env-backup.js'
import {write} from './uninstall-fixtures.js'

const roots = []
const ORIGINAL = 'vmalloc=380m bmem=768m@1279m'
const OURS = `${ORIGINAL} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`
const BYTES = 256 * 1024

const partitionWith = (memconfig, extra = 'A=1') => {
  const bytes = Buffer.alloc(BYTES, 0xff)
  bytes.write(`\0STARTUP=boot\0MEMCONFIG=${memconfig}\0${extra}\0`)
  bytes.write('last', BYTES - 4)
  return bytes
}

const makeBox = ({source = partitionWith(ORIGINAL), images = {}, dd = null, unread = null, sectors = BYTES / 512} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'env-backup-'))
  roots.push(root)
  const folder = path.join(root, 'root/freetvbox/backup')
  for (const place of ['dev', 'tmp', 'bin']) fs.mkdirSync(path.join(root, place))
  for (const name of ['mmcblk0p1', 'mmcblk0p2']) fs.writeFileSync(path.join(root, 'dev', name), source)
  if (dd) fs.writeFileSync(path.join(root, 'bin/dd'),
    `#!/bin/sh\nPATH=\${PATH#*:}\ndd ${dd}\n`, {mode: 0o755})
  if (unread) fs.writeFileSync(path.join(root, 'bin/cat'),
    `#!/bin/sh\nPATH=\${PATH#*:}\ncase "$1" in *${unread}) exit 1 ;; esac\nexec cat "$@"\n`, {mode: 0o755})
  for (const name of ['mmcblk0p1', 'mmcblk0p2']) write(root, `sys/class/block/${name}/size`, `${sectors}\n`)
  if (Object.keys(images).length) fs.mkdirSync(folder, {recursive: true})
  for (const [name, data] of Object.entries(images)) fs.writeFileSync(path.join(folder, name), data)
  const own = (text) => text.replaceAll('/dev/mmcblk', `${root}/dev/mmcblk`).replaceAll('/sys/class', `${root}/sys/class`)
    .replaceAll('/tmp/freetvbox', `${root}/tmp/freetvbox`).replaceAll('/root/freetvbox', `${root}/root/freetvbox`)
  const notes = []
  const shell = {
    run: async (command) => {
      const {status, stdout} = spawnSync('sh', ['-c', own(command)],
        {encoding: 'utf8', env: {...process.env, PATH: `${root}/bin:${process.env.PATH}`}})
      return {code: status, output: stdout.trim()}
    },
    upload: async ({data, path: file}) => fs.writeFileSync(own(file), own(data.toString())),
  }
  return {shell, notes, backUp: () => backUpEnvironment({shell, ui: {note: (text) => notes.push(text)}}),
    read: (name) => fs.readFileSync(path.join(folder, name)), files: () => fs.readdirSync(folder).sort(),
    change: (data) => ['mmcblk0p1', 'mmcblk0p2'].forEach((name) => fs.writeFileSync(path.join(root, 'dev', name), data))}
}

const WRONG_LAST_BYTE = `"$@"; { dd "$1" bs=${BYTES - 1} count=1; printf X; } > "\${2#of=}"`

const isSame = (found, wanted) => assert.ok(found.equals(wanted), 'the backup differs')

after(() => roots.forEach((root) => fs.rmSync(root, {recursive: true, force: true})))

test('the first backup is a whole copy, and a later install on a changed box leaves it alone', async () => {
  const box = makeBox()
  await box.backUp()
  assert.deepEqual(box.files(), ['mmcblk0p1.img', 'mmcblk0p2.img'])
  isSame(box.read('mmcblk0p1.img'), partitionWith(ORIGINAL))
  box.change(partitionWith(OURS))
  await box.backUp()
  assert.deepEqual(box.files(), ['mmcblk0p1.img', 'mmcblk0p2.img'])
  isSame(box.read('mmcblk0p1.img'), partitionWith(ORIGINAL))
  assert.match(box.notes.at(-1), /KEPT$/)
})

test('a cut or empty backup of an earlier version is made again from the original settings', async () => {
  for (const bad of [partitionWith(ORIGINAL).subarray(0, 65536), Buffer.alloc(0), Buffer.alloc(BYTES)]) {
    const box = makeBox({images: {'mmcblk0p1.img': bad}})
    await box.backUp()
    isSame(box.read('mmcblk0p1.img'), partitionWith(ORIGINAL))
    isSame(box.read('mmcblk0p1.img.bad'), bad)
  }
})

test('a changed box never gives a backup with the name of the original', async () => {
  const cut = partitionWith(ORIGINAL).subarray(0, 65536)
  const box = makeBox({source: partitionWith(OURS), images: {'mmcblk0p1.img': cut}})
  await box.backUp()
  assert.deepEqual(box.files(), ['mmcblk0p1.changed.img', 'mmcblk0p1.img.bad', 'mmcblk0p2.changed.img'])
  isSame(box.read('mmcblk0p1.changed.img'), partitionWith(OURS))
  box.change(partitionWith(ORIGINAL))
  await box.backUp()
  isSame(box.read('mmcblk0p1.img'), partitionWith(ORIGINAL))
  isSame(box.read('mmcblk0p1.img.bad'), cut)
})

test('a good backup stays when the original settings differ now, with a copy of these beside it', async () => {
  const older = partitionWith(ORIGINAL, 'A=0')
  const box = makeBox({images: {'mmcblk0p1.img': older, 'mmcblk0p2.img': older}})
  await box.backUp()
  isSame(box.read('mmcblk0p1.img'), older)
  isSame(box.read('mmcblk0p1.newer.img'), partitionWith(ORIGINAL))
})

test('a copy that fails or comes out short stops the install and leaves no backup', async () => {
  for (const dd of ['"$@"; exit 1', '"$@" count=1', WRONG_LAST_BYTE]) {
    const box = makeBox({dd})
    await assert.rejects(box.backUp(), /Could not back up \/dev\/mmcblk0p1/)
    assert.deepEqual(box.files(), [])
    const good = makeBox({dd, images: {'mmcblk0p1.img': partitionWith(ORIGINAL), 'mmcblk0p2.img': partitionWith(ORIGINAL, 'A=0')}})
    await good.backUp()
    isSame(good.read('mmcblk0p2.img'), partitionWith(ORIGINAL, 'A=0'))
  }
})

test('a copy that is shorter than the size that the box gives for the partition stops the install', async () => {
  const box = makeBox({sectors: BYTES / 512 + 8})
  await assert.rejects(box.backUp(), /Could not back up/)
  assert.deepEqual(box.files(), [])
})

test('a good backup that cannot be read stays under its name, on a changed and on an original box', async () => {
  const good = partitionWith(ORIGINAL, 'A=0')
  const cut = good.subarray(0, 4096)
  for (const images of [{'mmcblk0p1.img': good}, {'mmcblk0p1.img': good, 'mmcblk0p1.img.bad': cut}]) {
    for (const memconfig of [OURS, ORIGINAL]) {
      const box = makeBox({source: partitionWith(memconfig), images, unread: 'p1.img'})
      await box.backUp()
      for (const [name, data] of Object.entries(images)) isSame(box.read(name), data)
      assert.equal(box.files().includes('mmcblk0p1.newer.img'), memconfig === ORIGINAL)
    }
  }
})

test('no backup of an earlier install is ever deleted or replaced', async () => {
  const cuts = [1, 2, 3].map((number) => partitionWith(ORIGINAL, `A=${number}`).subarray(0, 4096 * number))
  const box = makeBox({images: {'mmcblk0p1.img': cuts[0], 'mmcblk0p1.img.bad': cuts[1], 'mmcblk0p1.img.bad2': cuts[2],
    'mmcblk0p2.img': partitionWith(ORIGINAL, 'A=0'), 'mmcblk0p2.newer.img': partitionWith(ORIGINAL, 'A=9')}})
  await box.backUp()
  await box.backUp()
  isSame(box.read('mmcblk0p1.img.bad'), cuts[1])
  isSame(box.read('mmcblk0p1.img.bad2'), cuts[2])
  isSame(box.read('mmcblk0p1.img.bad3'), cuts[0])
  isSame(box.read('mmcblk0p2.newer.img'), partitionWith(ORIGINAL, 'A=9'))
  isSame(box.read('mmcblk0p2.newer2.img'), partitionWith(ORIGINAL))
  assert.equal(box.files().length, 7)
})
