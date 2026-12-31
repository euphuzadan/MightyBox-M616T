import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {agreeInTerminal, inspectDrive, setUpDrive} from '../src/drive-setup.js'
import {driveScript} from '../src/drive-script.js'
import {driveToSetUp, install, prepareDrive} from '../src/install.js'
import {setUpDriveInBox} from '../src/manage.js'
import * as box from '../src/box.js'
import {ERASE_STOPPED, SET_UP_STOPPED, stoppedLineOf} from '../src/stopped-lines.js'
import {createUi} from '../src/ui.js'

const DRIVE = {state: 'empty', model: 'WDC WD10EURX-63U', sectors: '1953525168',
  name: 'WDC WD10EURX-63U, 1 TB', isBig: false}

const USED = {state: 'used', model: 'ST1000DM010-2EP102', sectors: '1953525168', isBig: false,
  name: 'ST1000DM010-2EP102, 1 TB', kinds: ['windows'], hasFetchTrace: false, isCut: false, print: 'a'.repeat(32)}
const UNKNOWN = {...USED, kinds: []}
const WAS_FETCH = {...USED, hasFetchTrace: true}

const makeUi = ({answer = null, interactive = true, assumeYes = false} = {}) => {
  const lines = []
  const add = (text) => { lines.push(String(text ?? '')) }
  return {lines, line: add, title: add, info: add, warn: add,
    table: (rows) => rows.forEach((row) => add(row.join(' '))),
    step: async (label, action) => (add(label), action()), interactive: () => interactive,
    canAnswer: () => assumeYes || interactive, confirm: async () => assumeYes, ask: async () => answer}
}

const makeShell = (answerTo) => {
  const commands = []
  return {commands, close: () => commands.push('close'), upload: async () => {},
    run: async (command) => {
      commands.push(command)
      return {code: 0, output: '', ...answerTo(command)}
    }}
}

const isWrite = (command) => / prepare |mkfs|fdisk/.test(command)

test('only the typed word agrees', async () => {
  for (const [answer, agreed] of [['set up', true], [' Set Up ', true], ['y', false], ['yes', false],
    ['', false], [null, false]]) {
    assert.equal(await agreeInTerminal({ui: makeUi({answer}), drive: DRIVE}), agreed, String(answer))
  }
})

test('the question says what the drive is, that it is untested, and where the guide is', async () => {
  const ui = makeUi()
  await agreeInTerminal({ui, drive: {...DRIVE, isBig: true}})
  const text = ui.lines.join('\n')
  for (const part of ['WDC WD10EURX-63U, 1 TB', 'This feature is currently untested.',
    'current AI model', 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/hard-drive.md', 'bigger than 1 TB']) {
    assert.ok(text.includes(part), part)
  }
})

test('nobody at the keyboard, or --yes, stops before the question', async () => {
  await assert.rejects(agreeInTerminal({ui: makeUi({interactive: false}), drive: DRIVE}),
    {code: 'drive-needs-person'})
  await assert.rejects(agreeInTerminal({ui: createUi({quiet: true, assumeYes: true}), drive: DRIVE}),
    {code: 'drive-needs-person'})
})

const facts = () => ({storage: {ok: false, reason: 'no-drive', drive: DRIVE}})

test('without agreement nothing is prepared', async () => {
  const prepared = []
  const prepare = async () => prepared.push('prepared')
  for (const agree of [async () => false, async () => undefined, async () => 'yes']) {
    assert.equal(await prepareDrive({shell: makeShell(() => {}), ui: makeUi(), facts: facts(), agree,
      prepare}), false)
  }
  assert.deepEqual(prepared, [])
})

test('after the set-up the drive is checked again and the install has its free space', async () => {
  const shell = makeShell((command) => ({output: /-b \/dev\/sda1/.test(command) ? 'present'
    : /df -k/.test(command) ? '/dev/sda1 976000000 33000 975967000 1% /tmp/sda1' : ''}))
  const seen = facts()
  assert.equal(await prepareDrive({shell, ui: makeUi(), facts: seen, agree: async () => true,
    prepare: async () => {}}), true)
  assert.equal(seen.storage.ok, true)
  assert.equal(Math.round(seen.storage.freeGb), 931)
})

test('a drive that can not be mounted is never read as empty and never written', async () => {
  const shell = makeShell((command) => /-b \/dev\/sda1/.test(command) ? {output: 'present'}
    : /mount -t xfs/.test(command) ? {code: 32} : {})
  assert.deepEqual(await box.checkStorage(shell), {ok: false, reason: 'mount-failed', device: '/dev/sda1'})
  assert.deepEqual(shell.commands.filter(isWrite), [])
})

const stopWith = (code) => async () => { throw Object.assign(new Error(code), {code}) }

test('a drive that can not be mounted gets a look, and a full drive never does', async () => {
  const look = (reason, inspect) => driveToSetUp({storage: {reason, freeGb: 1}, phoenix: null, inspect})
  for (const reason of ['no-drive', 'unfinished-drive', 'mount-failed']) {
    assert.equal(await look(reason, async () => USED), USED)
    await assert.rejects(look(reason, stopWith('drive-keep-drive')), {code: 'drive-keep-drive'})
  }
  await assert.rejects(look('full', async () => assert.fail('a full drive was looked at')), /only 1\.0 GB free/)
  for (const code of ['drive-not-service-mode', 'drive-unknown']) {
    await assert.rejects(look('mount-failed', stopWith(code)), {code: 'drive-mount-failed'})
  }
})

const askedOf = async ({drive = USED, ...options}) => {
  const ui = makeUi(options)
  const agreed = await agreeInTerminal({ui, drive})
  return {agreed, text: ui.lines.join('\n')}
}

test('only the typed word erases, and a doubtful drive needs the longer one', async () => {
  for (const [drive, word, other] of [[USED, 'erase', 'erase anyway'], [UNKNOWN, 'erase anyway', 'erase'],
    [WAS_FETCH, 'erase anyway', 'erase']]) {
    for (const answer of [other, 'y', 'yes', 'set up', '', null]) {
      assert.equal((await askedOf({drive, answer})).agreed, false, String(answer))
    }
    assert.equal((await askedOf({drive, answer: ` ${word.toUpperCase()} `})).agreed, true)
  }
})

test('the question shows the drive, what is on it and what is lost', async () => {
  const cases = [[USED, 'It\'s formatted for Windows.'], [UNKNOWN, 'in a format that isn\'t known'],
    [WAS_FETCH, 'Old TV recordings may still be on this drive.'],
    [{...UNKNOWN, isCut: true}, 'An earlier erase of this drive didn\'t finish.']]
  for (const [drive, line] of cases) {
    const {text} = await askedOf({drive})
    for (const part of ['ST1000DM010-2EP102, 1 TB', line, 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/hard-drive.md']) {
      assert.ok(text.includes(part), part)
    }
  }
})

test('--yes, or nobody at the keyboard, never erases and says which word to type', async () => {
  for (const assumeYes of [true, false]) {
    for (const [drive, word] of [[USED, 'erase'], [{...USED, isCut: true, kinds: []}, 'erase'],
      [UNKNOWN, 'erase anyway'], [WAS_FETCH, 'erase anyway']]) {
      const error = await askedOf({drive, assumeYes, interactive: false, answer: word}).catch((stop) => stop)
      assert.equal(error.code, 'drive-needs-person')
      assert.ok(error.advice.includes(`type "${word}" when it asks`), error.advice)
    }
  }
})

test('the box waits for the signal, and a lost connection before it sends none', async () => {
  const lost = async (drive, failsAt, log = 'STAGE ready') => {
    const shell = makeShell((command) => {
      if (failsAt.test(command)) throw new Error('connection closed')
      return /^cat /.test(command) ? {output: log} : {}
    })
    const error = await setUpDrive({shell, ui: makeUi(), drive, pollMs: 1}).catch((stop) => stop)
    return {error, isSent: shell.commands.some((command) => /^: >/.test(command))}
  }
  for (const drive of [USED, DRIVE]) {
    const before = await lost(drive, /^cat /)
    assert.equal(before.isSent, false)
    assert.match(before.error.advice, /^The set-up didn't start\./)
    assert.equal(before.error.stoppedLine, undefined)
    const after = await lost(drive, /^: >/)
    assert.match(after.error.advice, /can still be running/)
    assert.equal(after.error.stoppedLine, drive === USED ? ERASE_STOPPED : undefined)
  }
})

test('a finish of an earlier set-up never says that the drive was empty', async () => {
  const error = await setUpDrive({shell: scriptShell(['STAGE write\nSTOP format-failed']), ui: makeUi(),
    drive: {...DRIVE, state: 'unfinished'}, pollMs: 1}).catch((stop) => stop)
  assert.equal(stoppedLineOf(error), SET_UP_STOPPED)
})

test('a drive with an unfinished mark is not mounted', async () => {
  const shell = makeShell((command) => /-b \/dev\/sda1/.test(command) ? {output: 'present'}
    : /FREETVBOX DRIVE SETUP/.test(command) ? {output: 'UNFINISHED'} : {})
  assert.deepEqual(await box.checkStorage(shell), {ok: false, reason: 'unfinished-drive'})
  assert.ok(!shell.commands.some((command) => /mount -t/.test(command)))
})

const payload = {manifest: {files: {}}, home: {}, data: {}, welcome: {}, copy: {}}
const lookEmpty = async () => ({mac: '02:00:00:00:00:40', firmware: {id: 'x', name: 'Known'}, tuners: 4,
  hashes: {}, phoenix: null, storage: facts().storage, identity: {model: 'M616T', chips: ['brcm,bcm7439b0'],
    boltVersion: '1', factoryVersion: '1.0.1832', tuners: 4}})

test('an install without the word changes nothing on the box', async () => {
  const shell = makeShell(() => ({}))
  const result = await install({host: 'box', ui: makeUi({answer: 'y', assumeYes: true}),
    connect: async () => shell, look: lookEmpty, readPayload: async () => payload}).catch((error) => error)
  assert.deepEqual(result, {cancelled: true})
  assert.deepEqual(shell.commands, ['close'])
})

test('the app sets up only the drive that was on the screen', async () => {
  const shell = makeShell(() => ({}))
  await assert.rejects(setUpDriveInBox({host: 'box', ui: makeUi(), drive: {...DRIVE, sectors: '5'},
    connect: async () => shell, look: lookEmpty, readPayload: async () => payload}),
  /isn't the same as before/)
  assert.deepEqual(shell.commands, ['close'])
})

test('the app erases only the drive that was on the screen, and only with the word', async () => {
  const lookUsed = async () => ({...await lookEmpty(), storage: {ok: false, drive: USED}})
  const run = (drive, typed) => {
    const shell = makeShell(() => ({}))
    return setUpDriveInBox({host: 'box', ui: makeUi(), drive, typed, connect: async () => shell, look: lookUsed,
      readPayload: async () => payload}).then(() => 'done', (error) => [error.message, shell.commands.filter(isWrite)])
  }
  for (const typed of [undefined, null, '', true, 'yes', 'erase anyway']) {
    assert.deepEqual(await run(USED, typed), ['The word to erase the hard drive wasn\'t typed.', []])
  }
  for (const drive of [{...USED, print: 'b'.repeat(32)}, {...USED, model: 'OTHER'}, DRIVE]) {
    assert.deepEqual(await run(drive, 'erase'), ['The hard drive isn\'t the same as before.', []])
  }
})

const scriptShell = (logs) => makeShell((command) => / look$/.test(command)
  ? {output: `SECTORS ${DRIVE.sectors}\nMODEL ${DRIVE.model}\nSTATE unread`}
  : /^cat /.test(command) ? {output: logs.length > 1 ? logs.shift() : logs[0]} : {})

test('the reading ends with a drive or with the reason of the box', async () => {
  const empty = await inspectDrive({shell: scriptShell(['READ 256 4096', 'STAGE done']), pollMs: 1})
  assert.deepEqual(empty, DRIVE)
  const used = scriptShell(['STOP not-empty 77', `KIND windows odd\nTRACE no\nCUT yes\nPRINT ${USED.print}\nSTAGE done`])
  assert.deepEqual(await inspectDrive({shell: used, pollMs: 1}),
    {...USED, model: DRIVE.model, name: DRIVE.name})
  await assert.rejects(inspectDrive({shell: scriptShell(['STOP not-empty 77', 'KIND windows\nSTAGE done']), pollMs: 1}),
    {code: 'drive-unknown'})
  await assert.rejects(inspectDrive({shell: scriptShell(['STOP read-error 77']), pollMs: 1}),
    {code: 'drive-read-error', detail: '77'})
  await assert.rejects(inspectDrive({shell: scriptShell(['READ 256 4096\nENDED']), pollMs: 1}),
    {code: 'drive-unknown'})
})

test('a stop after the first write says that the drive is not ready', async () => {
  const run = (log) => setUpDrive({shell: scriptShell([log]), ui: makeUi(), drive: DRIVE, pollMs: 1})
    .catch((error) => error)
  assert.match((await run('STAGE check\nSTOP not-empty 3')).advice, /^Nothing was erased\./)
  for (const code of ['changed', 'other-table', 'format-failed', 'made-up']) {
    const {advice} = await run(`STAGE check\nSTAGE write\nSTOP ${code}`)
    assert.match(advice, /isn't ready yet/, code)
  }
})

test('a stopped erase says that the old files are gone only after the erase began', async () => {
  const run = (log) => setUpDrive({shell: scriptShell([log]), ui: makeUi(), drive: USED, pollMs: 1})
    .catch((error) => error)
  const before = await run('STAGE check\nSTOP changed')
  assert.equal(before.stoppedLine, undefined)
  for (const code of ['write-failed', 'read-error', 'restart-needed', 'format-failed']) {
    const {advice, stoppedLine} = await run(`STAGE check\nSTAGE erase\nSTOP ${code}`)
    assert.match(advice, /isn't ready yet/, code)
    assert.equal(stoppedLine, ERASE_STOPPED)
  }
})

test('a model name can not add a command', async () => {
  const shell = scriptShell(['STAGE done'])
  await assert.rejects(setUpDrive({shell, ui: makeUi(), drive: {...DRIVE, model: '\'; reboot'}, pollMs: 1}))
  await assert.rejects(setUpDrive({shell, ui: makeUi(), drive: {...USED, print: '; reboot'}, pollMs: 1}))
  assert.deepEqual(shell.commands, [])
})

test('no environment variable and no bare option starts the set-up', () => {
  const read = (name) => fs.readFileSync(new URL(name, import.meta.url), 'utf8')
  for (const name of ['../src/drive-setup.js', '../src/drive-words.js', '../src/drive-script.js']) {
    assert.doesNotMatch(read(name), /process\.env|assumeYes/, name)
  }
  for (const name of ['../bin/freetvbox.js', './cli-fixture.js']) {
    assert.doesNotMatch(read(name), /erase-drive|setUpDrive|setUpDriveInBox|prepareDrive/)
  }
  const script = driveScript()
  assert.doesNotMatch(script, /mkfs\.xfs[^\n]* -f/)
  assert.doesNotMatch(script, /@[A-Z_]+@/)
  assert.equal(spawnSync('sh', ['-n'], {input: script}).status, 0)
  assert.equal(path.isAbsolute(/^disk=\$root(.*)$/m.exec(script)[1]), true)
})
