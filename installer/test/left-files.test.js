import {describe, test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {STOCK, INSTALLED, STOPPED, assertUninstalled, at, envOf, sliceHash, write}
  from './uninstall-fixtures.js'
import {MAC, goBack, goBackToFetch, isBoxShell, onlyInBoxShell, quietUi, readPayload, remove, stuckBox}
  from './stuck-box.js'

const {startFetch} = await import('../src/failed-drive.js')
const {checkBox} = await import('../src/install.js')
const {labelBoxes} = await import('../src/uninstall-target.js')
const {followRunCommand} = await import('../src/uninstall.js')

const isClean = ({box}, runlevel = '1') => {
  assertUninstalled(box, {runlevel})
  assert.equal(sliceHash(box.p3, 256, 1620), sliceHash(box.p4, 256, 1620))
  assert.deepEqual(box.envWrites().slice(0, 1), ['MEMCONFIG'])
  assert.equal(box.reboots(), 1)
}

const bareBox = () => {
  const stuck = stuckBox()
  const {box} = stuck
  for (const name of ['tmp/sda1', 'root/mighty']) fs.rmSync(at(box, name), {recursive: true})
  for (const name of ['freetvboxd', 'start-freetvboxd.sh', 'boot-splash.raw', 'wifi.enabled']) {
    write(box.root, `tmp/sda1/freetvbox/${name}`, 'x')
  }
  fs.rmSync(box.upcoming)
  delete box.environment.UNINSTALL_UPCOMING_FILE
  return stuck
}

describe('the files of an earlier install', {concurrency: 4}, () => {
for (const [options, runlevel] of [[{deleteRecordings: true}, '1'], [{keepRecordings: true}, '1'],
  [{serviceMode: true}, '4']]) {
  test(`uninstall ${Object.keys(options)[0]} finishes when only the copied files are there`, async () => {
    const stuck = bareBox()
    assert.equal((await remove(stuck, options)).finished, true)
    isClean(stuck, runlevel)
  })
}

test('going back to Fetch finishes when only the copied files are there, and leaves nothing', async () => {
  const stuck = bareBox()
  await goBack(stuck)
  isClean(stuck)
  assert.deepEqual(fs.readdirSync(at(stuck.box, 'tmp/sda1')), [])
})

for (const [options, runlevel] of [[{deleteRecordings: true}, '1'], [{keepRecordings: true}, '1'],
  [{serviceMode: true}, '4']]) {
  test(`uninstall ${Object.keys(options)[0]} finishes on a box that never starts Freetvbox`, onlyInBoxShell, async () => {
    const stuck = stuckBox()
    const result = await remove(stuck, options)
    assert.equal(result.finished, true)
    isClean(stuck, runlevel)
  })
}

test('an uninstall that a box never started is carried on by the next try', onlyInBoxShell, async () => {
  const stuck = stuckBox({hasPending: false})
  assert.equal(stuck.box.sh(['request', 'b']).status, 0)
  assert.equal((await remove(stuck, {finish: true})).finished, true)
  isClean(stuck)
})

test('going back to Fetch takes the files off, and keeps recordings that are there', onlyInBoxShell, async () => {
  const stuck = stuckBox()
  assert.deepEqual(await goBack(stuck), {isRestarting: true})
  isClean(stuck)
  assert.equal(fs.readdirSync(at(stuck.box, 'tmp/sda1/freetvbox-kept')).length, 1)
})

test('start-fetch on the command line does the same', onlyInBoxShell, async () => {
  const stuck = stuckBox()
  const result = await startFetch({host: 'h', ui: quietUi, open: async () => stuck.shell, readPayload,
    readBoxes: async () => [], readState: async () => null, timing: {pauseMs: 0}})
  assert.deepEqual(result, {mac: MAC, serviceMode: false, isOlderBox: true})
  isClean(stuck)
})

test('a setting that cannot be written stops the way back, and the next try finishes it', async () => {
  const stuck = stuckBox({envToolFails: true})
  await assert.rejects(goBack(stuck), /The start-up setting MEMCONFIG couldn't be written/)
  assert.deepEqual([envOf(stuck.box.p1).MEMCONFIG, envOf(stuck.box.p1).RUNLEVEL, stuck.box.reboots()],
    [INSTALLED, '4', 0])
  assert.ok(fs.existsSync(at(stuck.box, 'root/freetvbox/hook.so')))
  stuck.box.fixEnvTool()
  await goBack(stuck)
  isClean(stuck)
})

for (const [name, spoil] of [
  ['a saved setting that does not match', (box) =>
    write(box.root, 'root/freetvbox/memconfig.original', 'vmalloc=1m bmem=2m\n')],
  ['copies that differ in another setting', (box) => fs.appendFileSync(box.p2, 'KERNEL=2\n')]]) {
  test(`${name} means that nothing is written, and the installer says what is left`, async () => {
    const stuck = stuckBox()
    spoil(stuck.box)
    await assert.rejects(goBack(stuck), ({message, advice}) =>
      /^Files of an earlier install are still on this box/.test(message) && /^Nothing was changed\./.test(advice))
    assert.deepEqual([stuck.box.envWrites(), stuck.box.reboots()], [[], 0])
    assert.ok(fs.existsSync(at(stuck.box, 'root/freetvbox/pending')))
  })
}


const restartOf = async ({box}) => {
  for (let tries = 0; tries < 600 && box.reboots() === 0; tries += 1) await new Promise((done) => setTimeout(done, 100))
  assert.ok(box.reboots() > 0, 'the box was not restarted')
}

const NEVER = {UNINSTALL_NEVER_STARTS: '1'}
const cutAfter = ({step, level = 'b'}) => {
  const stuck = stuckBox()
  assert.equal(stuck.box.sh(['request', level], NEVER).status, 0)
  assert.equal(stuck.box.sh(['run'], {...NEVER, UNINSTALL_STOP_AFTER: step}).status, STOPPED)
  return stuck
}

const goesOnThroughTheCheck = async (stuck, {hasFiles = true} = {}) => {
  const error = await checkBox({shell: stuck.shell}).catch((caught) => caught)
  assert.equal(error.message, 'Freetvbox can\'t go on this box yet (MEMCONFIG boot setting).')
  assert.deepEqual(error.olderBox, {mac: MAC, ...(hasFiles && {hasFiles: true})})
  await goBack(stuck)
  assertUninstalled(stuck.box, {runlevel: '1'})
  await restartOf(stuck)
}

const STEPS = ['check', 'fetch', 'keep', 'delete', 'trim', 'splash', 'boot-settings', 'hook', 'restart']
for (const step of STEPS) {
  const isQuick = step === 'hook'
  test(`a power cut after "${step}" leaves a way back in the installer`, {skip: !isBoxShell && !isQuick}, () =>
    goesOnThroughTheCheck(cutAfter({step}), {hasFiles: !['hook', 'restart'].includes(step)}))
}

const setCopy = (file, values) => fs.writeFileSync(file, Object.entries({...envOf(file), ...values})
  .map(([name, value]) => `${name}=${value}\n`).join(''))

for (const [name, step, values] of [
  ['the memory setting', 'splash', {MEMCONFIG: STOCK}],
  ['the start level', 'boot-settings', {RUNLEVEL: '4'}]]) {
  for (const copy of ['p1', 'p2']) {
    test(`a power cut with ${name} written in one copy leaves a way back (${copy})`, onlyInBoxShell, async () => {
      const stuck = cutAfter({step})
      setCopy(stuck.box[copy], values)
      await goesOnThroughTheCheck(stuck)
    })
  }
}

test('a box put in Service Mode again after a cut late in the removal still has a way back', onlyInBoxShell, async () => {
  const stuck = cutAfter({step: 'boot-settings'})
  for (const copy of ['p1', 'p2']) setCopy(stuck.box[copy], {RUNLEVEL: '4'})
  await goesOnThroughTheCheck(stuck)
})

for (const gone of [['uninstall'], ['uninstall', 'memconfig.original'], ['uninstall', 'memconfig.original', 'boot.sh', 'hook.so']]) {
  test(`a cut while the last folder is deleted, with ${gone.join(', ')} gone, leaves a way back`, onlyInBoxShell,
    async () => {
      const stuck = cutAfter({step: 'boot-settings'})
      for (const name of gone) fs.rmSync(at(stuck.box, `root/freetvbox/${name}`), {recursive: true})
      await goesOnThroughTheCheck(stuck)
      assert.equal(fs.existsSync(at(stuck.box, 'root/freetvbox')), false)
    })
}

const shownInTheApp = async ({shell}) => {
  const [found] = await labelBoxes({boxes: [{host: 'h', kind: 'service-mode'}], readBoxes: async () => [],
    open: async () => shell})
  return [found.kind, found.uninstall]
}

const FINISHES = {
  'Finish the uninstall': (stuck) => remove(stuck, {finish: true}),
  'Go back to Fetch': (stuck) => goBack(stuck),
  'Finish the uninstall, stopped, then Go back to Fetch': async (stuck) => {
    stuck.box.sh(['run'], {...NEVER, UNINSTALL_STOP_AFTER: 'check'})
    await goBack(stuck)
  },
  'Go back to Fetch, stopped, then Finish the uninstall': async (stuck) => {
    stuck.box.sh(['back-to-fetch'], NEVER)
    stuck.box.sh(['run'], {...NEVER, UNINSTALL_STOP_AFTER: 'check'})
    assert.deepEqual(await shownInTheApp(stuck), ['unfinished', 'stopped'])
    await remove(stuck, {finish: true})
  }
}

for (const level of ['a', 'b']) {
  for (const [name, finish] of Object.entries(FINISHES)) {
    test(`a request (${level}) that never ran shows a way on, and "${name}" ends in Fetch`, async () => {
      const stuck = bareBox()
      assert.equal(stuck.box.sh(['request', level], NEVER).status, 0)
      assert.deepEqual(await shownInTheApp(stuck), ['unfinished', 'stopped'])
      assert.equal(stuck.box.reboots(), 0)
      await finish(stuck)
      assertUninstalled(stuck.box, {runlevel: '1'})
      await restartOf(stuck)
    })
  }
}

test('settings and game saves with no recordings are kept', async () => {
  const stuck = bareBox()
  write(stuck.box.root, 'tmp/sda1/freetvbox/games/saves/blocks.sav', 'save')
  await goBack(stuck)
  const [set] = fs.readdirSync(at(stuck.box, 'tmp/sda1/freetvbox-kept'))
  assert.ok(fs.existsSync(at(stuck.box, `tmp/sda1/freetvbox-kept/${set}/games/saves/blocks.sav`)))
})

test('a connection that drops does not stop the uninstall on the box', async () => {
  const stuck = bareBox()
  const {run} = stuck.shell
  stuck.shell.run = async (command, ...rest) => {
    if (command === followRunCommand()) throw new Error('closed')
    return run(command, ...rest)
  }
  await assert.rejects(goBack(stuck), ({code}) => code === 'uninstall-lost')
  await restartOf(stuck)
  isClean(stuck)
})

test('the stage on the box is read while the uninstall runs, and a run that is gone counts as stopped', async () => {
  const {box, shell} = bareBox()
  write(box.root, 'root/freetvbox/uninstall/screen',
    'running\nUninstalling Freetvbox\nStage 4 of 9: deleting Freetvbox files. Don\'t unplug the box.\n')
  write(box.root, 'tmp/freetvbox-uninstall-run.log', 'RUN_PID 99999999\n')
  const {output} = await shell.run(followRunCommand().replace('/proc/', `${box.root}/proc/`))
  assert.match(output, /^RUN_STAGE Stage 4 of 9: deleting Freetvbox files$/m)
  assert.match(output, /^RUN_GONE$/m)
})

test('the way back tells which stage it is at, and an unreadable installer changes nothing', async () => {
  const stuck = bareBox()
  const stages = []
  await assert.rejects(goBackToFetch({host: 'h', mac: MAC, connect: async () => stuck.shell,
    readPayload: async () => { throw new Error('lacks files') }}), ({advice}) => /^Nothing was changed\./.test(advice))
  assert.deepEqual(stuck.box.envWrites(), [])
  await goBackToFetch({host: 'h', mac: MAC, connect: async () => stuck.shell, readPayload, onStage: (text) => stages.push(text)})
  assert.equal(stages[0], 'Removing the files of the earlier install')
})
})
