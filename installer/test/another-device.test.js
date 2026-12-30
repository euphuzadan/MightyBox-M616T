import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'freetvbox-another-'))
const {hasFetchFiles, markOtherDevices} = await import('../src/mark-other-devices.js')
const {checkBox, connectToBox, install} = await import('../src/install.js')
const {setUpDriveInBox} = await import('../src/manage.js')
const {goBackToFetch} = await import('../src/back-to-fetch.js')
const {findEveryBox, probeEveryBox} = await import('../src/silent-box.js')

const BOX = {host: '192.168.1.40', kind: 'service-mode', banner: 'M616T login:'}
const RECORDER = {host: '192.168.1.7', kind: 'service-mode', banner: 'recorder login:'}
const ROUTER = {host: '192.168.1.1', kind: 'service-mode', banner: 'router login:'}
const OLD_INSTALL = {host: '192.168.1.41', kind: 'service-mode', banner: 'freetvbox-21d4 login:'}
const TABLE = `? (${BOX.host}) at c:56:5c:0:1a:2b on en0 ifscope [ethernet]
? (${RECORDER.host}) at 0:9:34:11:22:33 on en0 ifscope [ethernet]
? (${ROUTER.host}) at 2:0:0:0:0:1 on en0 ifscope [ethernet]`

const mark = ({boxes, table = TABLE, fetchHosts = []}) => markOtherDevices({boxes,
  readArp: async () => table, isFetch: async ({host}) => fetchHosts.includes(host)})
const others = (boxes) => boxes.filter(({isOther}) => isOther).map(({host}) => host)

test('a recorder and a router are listed last as other devices, the box first', async () => {
  const marked = await mark({boxes: [ROUTER, RECORDER, BOX]})
  assert.deepEqual(marked.map(({host}) => host), [BOX.host, ROUTER.host, RECORDER.host])
  assert.deepEqual(others(marked), [ROUTER.host, RECORDER.host])
})

test('a Fetch box behind another MAC, or in no table, is still a Fetch box', async () => {
  const behindRepeater = TABLE.replace('c:56:5c:0:1a:2b', '2:0:0:0:0:9')
  for (const table of [behindRepeater, '']) {
    assert.deepEqual(others(await mark({boxes: [BOX], table, fetchHosts: [BOX.host]})), [])
  }
  const failing = await markOtherDevices({boxes: [BOX], isFetch: async () => true,
    readArp: async () => { throw new Error('no arp') }})
  assert.deepEqual(failing, [BOX])
})

test('a device in doubt stays in the list', async () => {
  assert.deepEqual(await mark({boxes: [BOX], table: ''}), [{...BOX, isOther: true}])
})

test('a box with the Freetvbox login name, or with Freetvbox running, is never in doubt', async () => {
  const running = {host: '192.168.1.52', kind: 'installed', mac: 'bc:14:ef:00:00:01'}
  const boxes = [OLD_INSTALL, {...OLD_INSTALL, banner: 'freetvbox login:'}, running]
  assert.deepEqual(await markOtherDevices({boxes, readArp: async () => assert.fail('not needed'),
    isFetch: async () => assert.fail('a login was sent')}), boxes)
})

test('the search and a typed address both tell the devices apart', async () => {
  const access = {readArp: async () => TABLE, isFetch: async () => false, readBoxes: async () => []}
  const found = await findEveryBox({find: async () => [RECORDER, BOX], ...access})
  assert.deepEqual(found, [BOX, {...RECORDER, isOther: true}])
  const probed = (box) => probeEveryBox({host: box.host, probe: async () => box, ...access})
  assert.equal((await probed(RECORDER)).isOther, true)
  assert.equal((await probed(BOX)).isOther, undefined)
})

test('the Fetch files decide, with one command that changes nothing', async () => {
  const commands = []
  const shell = (output) => async () => ({close: () => {}, run: async (command) => {
    commands.push(command)
    return {code: 0, output}
  }})
  assert.equal(await hasFetchFiles({host: BOX.host, open: shell('FETCH_FILES')}), true)
  assert.equal(await hasFetchFiles({host: BOX.host, open: shell('')}), false)
  const locked = async () => { throw Object.assign(new Error('password'), {code: 'auth'}) }
  assert.equal(await hasFetchFiles({host: BOX.host, open: locked}), false)
  assert.deepEqual([...new Set(commands)], ['[ -d /home/hybroad/lib ] && echo FETCH_FILES; true'])
})

const RECORDER_ANSWERS = [
  [/^cat \/sys\/class\/net\/eth0\/address; echo "@@"/, ['00:09:34:11:22:33', '', 'root=/dev/mmcblk0p3',
    '0', '', '0', 'absent', 'current', 'current', '192.168.1.7/24'].join('\n@@\n')],
  [/^cat \/sys\/class\/net\/eth0\/address/, '00:09:34:11:22:33'],
  [/device-tree/, '\n@@\nbrcm,bcm7252s\n@@\n\n@@\n\n@@\n'],
]
const WRITES = new RegExp('(^|[;&|({] *)(mount|umount|mkdir|rm|mv|cp|touch|dd +of|mkfs\\S*|fdisk|sfdisk|' +
  'kill|killall|reboot|sync|setsid)\\b|-env +-[sw]|-setenv|(^|[^0-9&2])>+ *(?!/dev/null|&)\\S')
const quiet = new Proxy({}, {get: (_target, name) => name === 'step'
  ? async (_label, action) => action() : name === 'interactive' ? () => false : () => {}})

const recorder = () => {
  const commands = []
  const shell = {host: RECORDER.host, close: () => {},
    upload: async ({path: file}) => assert.fail(`${file} was sent`),
    openStream: async () => assert.fail('a stream was opened'),
    run: async (command) => {
      commands.push(command)
      return {code: 0, output: RECORDER_ANSWERS.find(([part]) => part.test(command))?.[1] ?? ''}
    }}
  const connect = ({host, ui}) => connectToBox({host, ui, status: async () => null,
    readMac: async () => null, openTelnet: async () => shell})
  return {commands, connect}
}

const NOT_A_BOX = /Freetvbox cannot use this box: Model is unreadable, not M616T/
const payload = {files: [], manifest: {}}
const STARTS = {
  'the install': ({connect}) => install({host: RECORDER.host, ui: quiet, connect,
    readPayload: async () => payload}),
  'the check': ({connect}) => connect({host: RECORDER.host, ui: quiet})
    .then((shell) => checkBox({shell})),
  'the drive set-up': ({connect}) => setUpDriveInBox({host: RECORDER.host, ui: quiet, connect,
    drive: {state: 'empty'}, readPayload: async () => payload}),
  'the way back to Fetch': ({connect}) => goBackToFetch({host: RECORDER.host, ui: quiet, connect,
    mac: '00:09:34:11:22:33'}),
}

for (const [name, start] of Object.entries(STARTS)) {
  test(`${name} stops on another recorder before it changes anything`, async () => {
    const device = recorder()
    await assert.rejects(start(device), name === 'the way back to Fetch'
      ? /start-up settings of the box aren't the usual ones/ : NOT_A_BOX)
    assert.ok(device.commands.length > 1)
    for (const command of device.commands) assert.doesNotMatch(command, WRITES)
  })
}

test('the pattern for commands that change a device finds the ones of the installer', () => {
  for (const command of ['mkdir -p /tmp/sda1 && mount -t xfs /dev/sda1 /tmp/sda1', 'sync; reboot',
    ': > /root/x', "printf 'a' >> '/root/x'"]) assert.match(command, WRITES)
})
