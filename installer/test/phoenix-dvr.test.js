import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {checkBox, fullDriveAdvice, notBackAdvice, stateRow} from '../src/install.js'
import {findPhoenixSigns, phoenixNotice, phoenixSigns, phoenixSignsCommand, requireStickOut}
  from '../src/phoenix-dvr.js'
import {PHOENIX_DVR} from '../src/phoenix-dvr-names.js'

const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const START_UP = 'waitusb -t=10 && batch -fatfs usbdisk0:phoenix/b11.txt'
const DRIVE = '/dev/sda1 /tmp/sda1 xfs rw 0 0'
const STICK = '/dev/sdb1 /mnt/usb1 vfat rw 0 0'

const makeRoot = ({folders = [], mounts = [DRIVE], files = {}, buses = {sda1: 'ata1', sdb1: 'usb2'}}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'phoenix-signs-'))
  const write = (name, text) => {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text)
  }
  for (const folder of folders) fs.mkdirSync(path.join(root, 'tmp/sda1', folder), {recursive: true})
  for (const [name, text] of Object.entries(files)) write(name, text)
  write('proc/mounts', `rootfs / rootfs rw 0 0\n${mounts.join('\n')}\n`)
  fs.mkdirSync(path.join(root, 'sys/class/block'), {recursive: true})
  for (const [name, bus] of Object.entries(buses)) {
    fs.symlinkSync(`../../devices/platform/${bus}/host0/block/${name}`,
      path.join(root, 'sys/class/block', name))
  }
  return root
}

const listing = (root) => fs.readdirSync(root, {recursive: true}).sort().join('\n')

const signsIn = ({environment, ...layout}) => {
  const root = makeRoot(layout)
  const before = listing(root)
  const {status, stdout, stderr} = spawnSync('sh', ['-c', phoenixSignsCommand({root})],
    {encoding: 'utf8'})
  assert.equal(status, 0, stderr)
  assert.equal(stderr, '')
  assert.equal(listing(root), before)
  fs.rmSync(root, {recursive: true})
  return phoenixSigns({output: stdout, environment})
}

const PHOENIX_STICK = {mounts: [DRIVE, STICK],
  files: {'mnt/usb1/phoenix/usb-id.txt': 'PHOENIX_INSTALLER_USB_V2\n'}}
const PHOENIX_FOLDERS = ['PVR', 'phoenix-pvr', 'phoenix-user-system', 'alpine-system']

test('the names belong to one known PhoenixDVR build', () => {
  assert.equal(PHOENIX_DVR.checkedBuild, 50)
})

test('PhoenixDVR folders only inform', async () => {
  const signs = signsIn({folders: PHOENIX_FOLDERS})
  assert.deepEqual(signs, {stick: false, files: true, recordings: true, startUpSetting: false})
  assert.match(phoenixNotice(signs), /^PhoenixDVR files are on the hard drive\./)
  await requireStickOut({signs, ui: noQuestions()})
})

test('the PhoenixDVR stick is found by its own id file', () => {
  assert.equal(signsIn(PHOENIX_STICK).stick, true)
  assert.equal(signsIn({...PHOENIX_STICK, files: {'mnt/usb1/phoenix/usb-id.txt':
    'PHOENIX_INSTALLER_USB_V2'}}).stick, true)
})

test('a stick with games is not a PhoenixDVR stick', () => {
  assert.equal(signsIn({mounts: [DRIVE, STICK], files: {'mnt/usb1/Games/phoenix.nes': 'game'}}), null)
})

test('folders and stick together give both signs', () => {
  const signs = signsIn({...PHOENIX_STICK, folders: PHOENIX_FOLDERS})
  assert.deepEqual([signs.stick, signs.files], [true, true])
})

test('an id file on the hard drive or on a drive that is not USB never stops an install', () => {
  assert.equal(signsIn({files: {'tmp/sda1/phoenix/usb-id.txt': 'PHOENIX_INSTALLER_USB_V2\n'}}), null)
  assert.equal(signsIn({...PHOENIX_STICK, buses: {sda1: 'ata1', sdb1: 'ata2'}}), null)
  assert.equal(signsIn({...PHOENIX_STICK, buses: {}}), null)
})

test('a changed layout that is not known gives no signs, so the install works as before', async () => {
  const signs = signsIn({folders: ['PVR', 'phoenix-next'], mounts: [DRIVE, STICK],
    files: {'mnt/usb1/phoenix/usb-id.txt': 'PHOENIX_INSTALLER_USB_V3\n'},
    environment: {STARTUP: 'boot usbdisk0:next/start.txt'}})
  assert.equal(signs, null)
  assert.equal(phoenixNotice(signs), null)
  assert.equal(stateRow({installed: false, phoenix: signs}), 'Stock')
  assert.doesNotMatch(fullDriveAdvice({phoenix: signs}) + notBackAdvice({phoenix: signs}), /Phoenix/)
  await requireStickOut({signs, ui: noQuestions()})
})

test('a box without /proc/mounts or a command that fails gives no signs', async () => {
  const shell = {run: async () => { throw new Error('timeout') }}
  assert.equal(await findPhoenixSigns({shell, environment: {}}), null)
  const {status, stdout} = spawnSync('sh', ['-c', phoenixSignsCommand({root: '/no-such-root'})],
    {encoding: 'utf8'})
  assert.deepEqual([status, stdout], [0, ''])
})

test('the start-up setting alone informs', () => {
  const signs = signsIn({environment: {STARTUP: START_UP}})
  assert.deepEqual(signs, {stick: false, files: false, recordings: false, startUpSetting: true})
  assert.match(phoenixNotice(signs), /start-up setting/)
  assert.equal(stateRow({installed: false, phoenix: signs}), 'Freetvbox not installed')
})

const noQuestions = () => ({interactive: () => true, warn: assert.fail, confirm: assert.fail})
const askingUi = (answer) => ({interactive: () => true, warn: () => {}, confirm: async () => answer})
const STICK_IN = {stick: true}

test('the stick stops the install, and the text says the way past', async () => {
  await assert.rejects(requireStickOut({signs: STICK_IN, ui: askingUi(false)}), (error) => {
    assert.equal(error.message, 'The PhoenixDVR USB stick is in the box.')
    assert.match(error.advice, /^Nothing was changed\. Take the stick out/)
    assert.match(error.advice, /--ignore-phoenix-stick\.$/)
    return true
  })
})

test('--yes does not skip the stop, but the question and the option do', async () => {
  const assumeYes = {interactive: () => false, warn: () => {}, confirm: async () => true}
  await assert.rejects(requireStickOut({signs: STICK_IN, ui: assumeYes}))
  await requireStickOut({signs: STICK_IN, ui: askingUi(true)})
  await requireStickOut({signs: STICK_IN, ui: assumeYes, ignore: true})
})

const ASSUMED_START_AFTER_PHOENIX = `HYBROAD_7252 rw runlevel=4 ${STOCK} HYBROAD_SECURE_BOOT`

const boxShell = ({freeKb, signs = '', startUp}) => {
  const commands = []
  const answers = [
    ['cat /sys/class/net/eth0/address; echo', ['0c:56:5c:00:00:01', 'Version 1.0.1832',
      ASSUMED_START_AFTER_PHOENIX, '4', '',
      '0', 'absent', 'current', 'current', '10.1.2.3/8'].join('\n@@\n')],
    ['strings /dev/mmcblk0p', `MEMCONFIG=${STOCK}\nBOLT_VERSION=1.29.2685\nRUNLEVEL=4` +
      (startUp ? `\nSTARTUP=${startUp}` : '')],
    ['dd if=/dev/mmcblk0p3', ['M616T', 'brcm,bcm7439b0', '0000000 162 122 000 000', 'v1',
      'Version 1.0.1832'].join('\n@@\n')],
    ['[ -b /dev/sda1 ]', 'present'],
    ["grep ' /tmp/sda1 '", 'xfs'],
    ['df -k /tmp/sda1', `/dev/sda1 976000000 1 ${freeKb} 1% /tmp/sda1`],
    ['ls /tmp/sda1/PVR', '35'],
    ['while read -r device', signs],
    ["grep ' /root '", 'ext4'],
  ]
  return {commands, run: async (command) => {
    commands.push(command)
    return {code: 0, output: answers.find(([start]) => command.startsWith(start))?.[1] ?? ''}
  }}
}

const SIGNS = 'PHOENIX_FOLDER phoenix-pvr\nPHOENIX_FOLDER alpine-system'

test('the box check reports the signs and writes nothing for them', async () => {
  const shell = boxShell({freeKb: 500000000, signs: SIGNS, startUp: START_UP})
  const facts = await checkBox({shell})
  assert.deepEqual(facts.phoenix,
    {stick: false, files: true, recordings: true, startUpSetting: true})
  const command = shell.commands.find((text) => text.includes('PHOENIX_FOLDER'))
  assert.doesNotMatch(command.replace(/2>\/dev\/null/g, ''), />|\brm\b|\bmv\b|\bmount /)
  assert.ok(shell.commands.every((text) => !text.includes('-env')))
  assert.equal((await checkBox({shell: boxShell({freeKb: 500000000})})).phoenix, null)
})

test('a full drive names the PhoenixDVR recordings only when they are there', async () => {
  const adviceFor = async (signs) => {
    const error = await checkBox({shell: boxShell({freeKb: 1048576, signs})}).catch((caught) => caught)
    assert.match(error.message, /only 1\.0 GB free/)
    return error.advice
  }
  assert.match(await adviceFor(SIGNS), /PhoenixDVR recordings in \/tmp\/sda1\/phoenix-pvr/)
  assert.equal(await adviceFor(''),
    'Old Fetch recordings live in /tmp/sda1/PVR. Copy off any you want, then free space.')
})

test('the advice for a box that did not come back names the stick only on such a box', () => {
  assert.match(notBackAdvice({phoenix: {files: true}}),
    /^If PhoenixDVR starts, take its USB stick out of the box\. Switch the box off and on/)
  assert.equal(notBackAdvice(), 'Switch the box off and on: it then boots with its original ' +
    'settings. Run install again, or "freetvbox doctor" to collect details.')
  assert.doesNotMatch(notBackAdvice({isKept: true}), /original settings/)
})
