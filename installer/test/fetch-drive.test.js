import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {CHECKED_MOUNT, DRIVE_FUNCTIONS, wholeDiskCommand} from '../src/fetch-drive.js'
import * as box from '../src/box.js'
import {BOOT_SCRIPT} from './uninstall-fixtures.js'

const SATA = 'devices/platform/strict-ahci.0/ata1/host0/target0:0:0/0:0:0:0/block/sda'
const USB = 'devices/f0470500.ehci/usb4/4-1/4-1:1.0/host2/target2:0:0/2:0:0:0/block/sda'

const sector = ({name = '', table = false} = {}) => {
  const bytes = Buffer.alloc(512)
  bytes.write(name)
  if (table) bytes.set([0x55, 0xaa], 510)
  return bytes
}

const isWholeDisk = ({first, bus = SATA, ports = ['ata1', 'ata2']}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'fetch-drive-'))
  const windows = process.platform === 'win32'
  for (const folder of ['dev', 'sys/block', ...(windows ? [] : [`sys/${path.dirname(bus)}`])]) {
    fs.mkdirSync(path.join(root, folder), {recursive: true})
  }
  for (const port of ports) {
    fs.mkdirSync(path.join(root, 'sys/devices/platform/strict-ahci.0', port), {recursive: true})
  }
  if (!windows) fs.symlinkSync(`../${bus}`, path.join(root, 'sys/block/sda'))
  if (first) fs.writeFileSync(path.join(root, 'dev/sda'), first)
  // Windows cannot represent Linux SCSI addresses in symlink targets.
  const fixture = windows ? 'readlink() { printf "%s\\n" "$TEST_LINK"; }\n' : ''
  const command = fixture + wholeDiskCommand().replaceAll('/dev/sda', './dev/sda')
    .replaceAll('/sys/block', './sys/block')
  try {
    const result = spawnSync('sh', ['-c', command], {encoding: 'utf8', cwd: root,
      env: {...process.env, TEST_LINK: `../${bus}`}})
    assert.equal(result.status, 0, String(result.error || result.stderr))
    return result.stdout.trim() === 'WHOLE_DISK'
  } finally {
    fs.rmSync(root, {recursive: true})
  }
}

test('only XFS from the first sector of the internal drive counts as a whole drive', () => {
  const xfs = sector({name: 'XFSB'})
  assert.equal(isWholeDisk({first: xfs}), true)
  assert.equal(isWholeDisk({first: xfs, bus: SATA.replace('ata1', 'ata3'), ports: ['ata3', 'ata4']}), true)
  const refused = {
    'a partition table': {first: sector({table: true})},
    'an old XFS name in front of a partition table': {first: sector({name: 'XFSB', table: true})},
    'a blank sector': {first: sector()},
    'another file system': {first: sector({name: 'XFSX'})},
    'a drive that gives no data': {first: Buffer.alloc(0)},
    'no drive': {},
    'a USB stick': {first: xfs, bus: USB},
    'the second port': {first: xfs, bus: SATA.replace('ata1', 'ata2')},
    'an unknown connection': {first: xfs, bus: 'devices/virtual/block/sda'},
  }
  for (const [name, drive] of Object.entries(refused)) assert.equal(isWholeDisk(drive), false, name)
})

test('the start of the box and the installer have the same rule', () => {
  const script = fs.readFileSync(BOOT_SCRIPT, 'utf8')
  assert.ok(script.includes(CHECKED_MOUNT))
  for (const name of ['whole_disk', 'internal_disk']) {
    const code = new RegExp(`^${name}\\(\\) \\{\\n[^]*?\\n\\}\\n`, 'm')
    assert.equal(script.match(code)[0], DRIVE_FUNCTIONS.match(code)[0], name)
  }
})

const shellOf = ({partition, whole, mountCode = 0, mounted = ''}) => {
  const commands = []
  return {commands, run: async (command) => {
    commands.push(command)
    if (command.startsWith('[ -b /dev/sda1 ]')) return {code: 0, output: partition ? 'present' : 'missing'}
    if (command.includes('echo WHOLE_DISK')) return {code: 0, output: whole ? 'WHOLE_DISK' : ''}
    if (command.startsWith('grep')) return {code: 0, output: mounted}
    if (command.includes('mount -t xfs')) return {code: mountCode, output: ''}
    if (command.startsWith('df -k')) return {code: 0, output: '/dev/sda 976000000 125304832 850000000 13% /tmp/sda1'}
    return {code: 0, output: command.startsWith('ls ') ? '7' : ''}
  }}
}

test('the storage check mounts a whole drive and says which device it used', async () => {
  const shell = shellOf({whole: true})
  const storage = await box.checkStorage(shell)
  assert.deepEqual([storage.ok, storage.device, storage.oldRecordings], [true, '/dev/sda', 7])
  assert.ok(shell.commands.some((command) => command.endsWith('checked_mount /dev/sda')))
  const again = shellOf({whole: true, mounted: 'xfs'})
  assert.equal((await box.checkStorage(again)).device, '/dev/sda')
  assert.ok(again.commands.some((command) => command.endsWith('checked_mount /dev/sda existing')))
  assert.deepEqual(await box.checkStorage(shellOf({whole: true, mountCode: 32})),
    {ok: false, reason: 'mount-failed', device: '/dev/sda'})
})

test('a partition is used without a look at the first sector', async () => {
  const shell = shellOf({partition: true, whole: true})
  assert.equal((await box.checkStorage(shell)).device, '/dev/sda1')
  assert.ok(!shell.commands.some((command) => command.includes('WHOLE_DISK')))
  assert.deepEqual(await box.checkStorage(shellOf({})), {ok: false, reason: 'no-drive'})
})

test('no other installer code names the device to mount', () => {
  const folder = new URL('../src/', import.meta.url)
  for (const name of fs.readdirSync(folder)) {
    if (['box.js', 'drive-script.js', 'fetch-drive.js'].includes(name)) continue
    assert.doesNotMatch(fs.readFileSync(new URL(name, folder), 'utf8'), /\/dev\/sda1/, name)
  }
})

test('a rejected disk stops installation before counting recordings or checking free space', async () => {
  for (const mounted of ['', 'xfs']) {
    const shell = shellOf({whole: true, mounted, mountCode: 1})
    assert.deepEqual(await box.checkStorage(shell), {ok: false, reason: 'mount-failed', device: '/dev/sda'})
    assert.ok(!shell.commands.some((command) => /^(df |ls )/.test(command)))
  }
})

test('disk validation rejects wrong mounts and missing or linked PVR before writable access', () => {
  const run = (mounts, setup = '') => {
    const cwd = fs.mkdtempSync(path.join(os.tmpdir(), 'checked-drive-'))
    try {
      return spawnSync('sh', ['-c', `
    set -e
    mkdir data
    printf '%s\\n' '${mounts}' > mounts
    mount() { echo "mount $*"; }
    umount() { echo "umount $*"; }
    ${setup}
    ${CHECKED_MOUNT.replaceAll('/tmp/sda1', 'data').replaceAll('/proc/mounts', 'mounts')}
    checked_mount /dev/sda
  `], {cwd, encoding: 'utf8'})
    } finally {
      fs.rmSync(cwd, {recursive: true})
    }
  }
  for (const setup of process.platform === 'win32' ? [''] : ['', 'mkdir other && ln -s other data/PVR']) {
    const result = run('', setup)
    assert.equal(result.status, 1, result.stderr)
    assert.equal(result.stdout, 'mount -t xfs -o ro,norecovery /dev/sda data\numount data\n')
  }
  for (const mounts of ['/dev/sdb data xfs rw,relatime', '/dev/sda data xfs ro,relatime',
    '/dev/sda data ext4 rw,relatime', '/dev/sda other xfs rw,relatime']) {
    const result = run(mounts, 'mkdir data/PVR')
    assert.equal(result.status, 1, result.stderr)
    assert.equal(result.stdout, '')
  }
  const good = run('', 'mkdir data/PVR')
  assert.equal(good.status, 0, good.stderr)
  assert.match(good.stdout, /umount data\nmount -t xfs \/dev\/sda data\n$/)
})
