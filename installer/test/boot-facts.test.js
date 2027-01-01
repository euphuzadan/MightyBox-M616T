import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import {bootFactLines, bootFactsCommand, withHiddenValues} from '../src/boot-facts.js'
import {makeFailureReport} from '../src/failure-report.js'
import {checkBox} from '../src/install.js'
import {doctor} from '../src/manage.js'
import {returnStateCommand} from '../src/fetch-return.js'

const MEMORY = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
const SERIAL = '709070001234'
const SETTINGS = `RUNLEVEL=4\nBOARDSN=${SERIAL}\nETH0_HWADDR=02:00:5e:10:20:30\n` +
  'BOLT_VERSION=1.29.2685\nACCOUNT=someone'

const factsOutput = ({first = SETTINGS, second = SETTINGS} = {}) => ['@@copy1', first, '@@copy2',
  second, '@@cmdline', `HYBROAD_7252 rw runlevel=4 ${MEMORY} HYBROAD_SECURE_BOOT serial=${SERIAL}`,
  '@@bolt', MEMORY, 'Delete MEMCONFIG env', '@@boltsum', '0123456789abcdef0123456789abcdef',
  '@@board', 'BCM97252SSV', '@@date', '2019-05-28 14:53:42', '@@tag', 'v1.29', '@@board-id',
  '0000000 000 000 000 020', '0000004', '@@product-id', '0000000 007 045 041 020', '0000004',
  '@@factory', 'Version 1.0.1832 -- Thu May 18 10:33:43 CST 2017', '@@kernel', '3.14.28-1.6']
  .join('\n')

test('the facts say which copy has the memory setting and what the running start used', () => {
  const lines = bootFactLines(factsOutput({second: `${SETTINGS}\nMEMCONFIG=${MEMORY}`}))
  for (const line of ['Boot settings, copy 1: MEMCONFIG is missing',
    'Boot settings, copy 2: MEMCONFIG is there', `Boot settings, copy 2: MEMCONFIG=${MEMORY}`,
    'Boot settings, copy 1: BOLT_VERSION=1.29.2685',
    `Memory words of the running start: ${MEMORY}`,
    'Other words of the running start: HYBROAD_7252 runlevel=4 HYBROAD_SECURE_BOOT',
    `Text in the BOLT program: ${MEMORY}`,
    'BOLT program: checksum 0123456789abcdef0123456789abcdef, built 2019-05-28 14:53:42, tag v1.29',
    'Board: BCM97252SSV, board id 00000010, product id 07252110',
    'Factory software: Version 1.0.1832 -- Thu May 18 10:33:43 CST 2017, kernel 3.14.28-1.6']) {
    assert.ok(lines.includes(line), line)
  }
})

test('the facts name every setting and hide the values that can identify a person', () => {
  const text = bootFactLines(factsOutput()).join('\n')
  assert.match(text, /BOARDSN=\(value hidden\)/)
  assert.match(text, /ACCOUNT=\(value hidden\)/)
  assert.doesNotMatch(text, new RegExp(`${SERIAL}|02:00:5e|someone`))
  assert.deepEqual(withHiddenValues({RUNLEVEL: '4', BOARDSN: SERIAL}),
    {RUNLEVEL: '4', BOARDSN: '(value hidden)'})
})

test('the facts show a memory setting in another form', () => {
  const lines = bootFactLines(factsOutput({first: `memconfig=${MEMORY}\n#SN${SERIAL} ${MEMORY}`}))
  assert.ok(lines.includes('Boot settings, copy 1: MEMCONFIG is missing'))
  assert.ok(lines.includes(`Boot settings, copy 1: memconfig=${MEMORY}`))
  assert.ok(lines.includes(`Boot settings, copy 1, loose text: ${MEMORY}`))
})

test('parts that cannot be read are said to be unknown', () => {
  const lines = bootFactLines('')
  assert.ok(lines.includes('Boot settings, copy 1: nothing could be read'))
  assert.ok(lines.includes('Memory words of the running start: none'))
  assert.ok(lines.includes('Board: unknown, board id unknown, product id unknown'))
})

test('the command parses as shell and only reads', () => {
  const command = bootFactsCommand()
  assert.equal(spawnSync('sh', ['-n', '-c', command]).status, 0)
  assert.doesNotMatch(command.replaceAll('2>/dev/null', ''), />|\b(dd|rm|mv|mount)\b|-env/)
})

const OLDER_MAC = '0c:56:5c:00:00:01'

const olderBox = (first = []) => boxWithout([...first,
  [returnStateCommand(), 'service-mode\noriginal=\ncomplete']])

const boxWithout = (first = []) => {
  const commands = []
  const answers = [
    ...first,
    ['{ echo "@@copy1"', factsOutput()],
    ['cat /sys/class/net/eth0/address; echo', ['0c:56:5c:00:00:01', 'Version 1.0.1832',
      `HYBROAD_7252 rw runlevel=4 ${MEMORY} HYBROAD_SECURE_BOOT`, '4', '',
      '0', 'absent', 'current', 'current', '10.1.2.3/8'].join('\n@@\n')],
    ['strings /dev/mmcblk0p', SETTINGS],
    ['dd if=/dev/mmcblk0p3', ['M616T', 'brcm,bcm7439b0', '0000000 162 122 000 000', 'v1.29',
      'Version 1.0.1832'].join('\n@@\n')],
    ['[ -b /dev/sda1 ]', 'present'],
    ["grep ' /tmp/sda1 '", 'xfs'],
    ['df -k /tmp/sda1', '/dev/sda1 976000000 1 500000000 1% /tmp/sda1'],
    ["grep ' /root '", 'ext4'],
  ]
  return {commands, close: () => {}, run: async (command) => {
    commands.push(command)
    return {code: 0, output: answers.find(([start]) => command.startsWith(start))?.[1] ?? ''}
  }}
}

test('a box with no memory setting stops, writes nothing and gives the facts', async () => {
  const shell = boxWithout()
  const error = await checkBox({shell}).catch((caught) => caught)
  assert.equal(error.message, 'The boot settings of this box have no memory setting (MEMCONFIG), ' +
    'so Freetvbox can\'t be installed on it yet.')
  assert.match(error.advice, /^Nothing was changed\. .*freetvbox doctor <address>/)
  assert.ok(error.boxDetails.includes('Boot settings, copy 1: MEMCONFIG is missing'))
  assert.ok(shell.commands.every((command) => !command.includes('-env')))
})

test('the stop at a missing memory setting offers the way back with the command for this box', async () => {
  const shell = {...olderBox(), host: '10.1.2.3'}
  for (const time of ['first', 'second']) {
    const error = await checkBox({shell}).catch((caught) => caught)
    assert.deepEqual(error.olderBox, {mac: OLDER_MAC}, time)
    assert.match(error.advice, /^Nothing was changed\. .*"freetvbox start-fetch 10\.1\.2\.3"/)
  }
  assert.ok(shell.commands.every((command) => !command.includes('-env')))
})

const BAD_DRIVES = {
  'no drive': [['[ -b /dev/sda1 ]', 'missing']],
  'a full drive': [['df -k /tmp/sda1', '/dev/sda1 976000000 975000000 1000 99% /tmp/sda1']],
}
const neverInspect = async () => assert.fail('The drive was read.')

for (const [name, answers] of Object.entries(BAD_DRIVES)) {
  test(`an older box with ${name} gets the way back to Fetch before its drive is read`, async () => {
    const error = await checkBox({shell: olderBox(answers), inspect: neverInspect}).catch((caught) => caught)
    assert.deepEqual([error.code, error.olderBox], ['memory-setting', {mac: OLDER_MAC}])
  })
}

test('an older box whose drive cannot be mounted gets the way back to Fetch', async () => {
  const shell = olderBox([["grep ' /tmp/sda1 '", '']])
  const {run} = shell
  shell.run = async (command) => command.startsWith('mkdir -p /tmp/sda1')
    ? {code: 1, output: ''} : run(command)
  const error = await checkBox({shell, inspect: neverInspect}).catch((caught) => caught)
  assert.deepEqual(error.olderBox, {mac: OLDER_MAC})
})

test('a box with the memory setting and no drive still has its drive read', async () => {
  const drive = {state: 'empty', model: 'x'}
  const shell = boxWithout([...BAD_DRIVES['no drive'],
    ['strings /dev/mmcblk0p', `${SETTINGS}\nMEMCONFIG=${MEMORY}`]])
  const {storage, original} = await checkBox({shell, inspect: async () => drive})
  assert.deepEqual([storage.drive, original], [drive, MEMORY])
})

for (const [name, answers] of [
  ['with an empty setting', [['strings /dev/mmcblk0p', `${SETTINGS}\nMEMCONFIG=`]]],
  ['with our files', [[returnStateCommand(), 'service-mode\nours\noriginal=\ncomplete']]],
  ['with an unread state', [[returnStateCommand(), '']]],
  ['outside Service Mode', [[returnStateCommand(), 'original=\ncomplete']]]]) {
  test(`the stop on a box ${name} keeps the bug report advice and offers no way back`, async () => {
    const error = await checkBox({shell: olderBox(answers)}).catch((caught) => caught)
    assert.equal(error.code, 'memory-setting')
    assert.equal(error.olderBox, null)
    assert.match(error.advice, /^Nothing was changed\. .*freetvbox doctor <address>/)
  })
}

const withLevels = (first, second) => ['1', '2'].map((number, index) =>
  [`strings /dev/mmcblk0p${number}`, `${SETTINGS.replace(/^RUNLEVEL=.*\n?/m, '')}\n${[first, second][index]}`])

test('a write that stopped between the two copies still offers the way back', async () => {
  for (const levels of [['RUNLEVEL=1', 'RUNLEVEL=4'], ['RUNLEVEL=4', 'RUNLEVEL=1']]) {
    const error = await checkBox({shell: olderBox(withLevels(...levels))}).catch((caught) => caught)
    assert.deepEqual([error.code, error.olderBox], ['memory-setting', {mac: OLDER_MAC}])
  }
})

test('copies that differ in anything else still stop the check', async () => {
  for (const [levels, advice] of [
    [['RUNLEVEL=1', 'RUNLEVEL=4\nKERNEL=7'], /Restart the box once/],
    [['RUNLEVEL=4', 'RUNLEVEL=9'], /Restart the box once/],
    [['RUNLEVEL=4', `RUNLEVEL=4\nMEMCONFIG=${MEMORY}`], /Restart the box once/],
    [['RUNLEVEL=1', `RUNLEVEL=1\nMEMCONFIG=${MEMORY}`], /^Leave the box on\. Don't switch it off/]]) {
    const error = await checkBox({shell: olderBox(withLevels(...levels))}).catch((caught) => caught)
    assert.equal(error.olderBox, undefined)
    assert.match(error.advice, advice)
  }
})

test('a connection that closes while the way back is read keeps the usual stop', async () => {
  const shell = olderBox()
  const {run} = shell
  shell.run = async (command) => {
    if (command === returnStateCommand()) throw new Error('The box closed the session.')
    return run(command)
  }
  const error = await checkBox({shell}).catch((caught) => caught)
  assert.deepEqual([error.code, error.olderBox], ['memory-setting', null])
})

test('the stop keeps its reason when the facts cannot be read', async () => {
  const shell = boxWithout()
  const {run} = shell
  shell.run = async (command) => {
    if (command.startsWith('{ echo "@@copy1"')) throw new Error('Timed out')
    return run(command)
  }
  const error = await checkBox({shell}).catch((caught) => caught)
  assert.match(error.message, /no memory setting/)
  assert.deepEqual(error.boxDetails, ['Not read: Timed out'])
})

test('doctor and the failure report hold the same facts, with no serial number', async () => {
  const report = await doctor({host: '192.168.1.51', connect: async () => boxWithout()})
  assert.deepEqual(Object.keys(report.recordingSpace), ['fetchGb', 'fetchFiles', 'freetvboxGb', 'hyhlshareGb', 'pvodGb'])
  const failure = await makeFailureReport({shell: boxWithout(), fingerprint: {}, reason: 'x'})
  for (const facts of [report.details.bootSettings, failure.box.bootSettings]) {
    assert.ok(facts.includes('Boot settings, copy 1: MEMCONFIG is missing'))
    assert.ok(facts.includes(`Memory words of the running start: ${MEMORY}`))
  }
  assert.equal(report.environment.BOLT_VERSION, '1.29.2685')
  assert.ok(![report, failure].some((held) => JSON.stringify(held).includes(SERIAL)))
})
