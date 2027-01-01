import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {spawnSync} from 'node:child_process'
import {followUninstall, watchCommand, parseWatch, isSetForFetch, NO_REPLY_MS}
  from '../src/follow-uninstall.js'
import {makeBox, requestOk, boot, at, write, writeTool, STOCK, INSTALLED} from './uninstall-fixtures.js'

const MAC = '0c:56:5c:00:00:01'
const WIFI = '0c:56:5c:8b:21:d4'
const HOST = '192.168.1.40'

const answer = ({mac = MAC, home = true, done = '', started = true, live = true, level = 'a', requested = true, screen = true, files = null, booted = null,
  start = INSTALLED, runlevel = 4, second = {start, runlevel}, title = 'Uninstalling Freetvbox',
  text = 'Stage 4 of 9: deleting Freetvbox files. Don\'t unplug the box.'} = {}) => [
  `MEMCONFIG=${start}`, `RUNLEVEL=${runlevel}`, null, `MEMCONFIG=${second.start}`,
  `RUNLEVEL=${second.runlevel}`, null].map((line) => line ? `start ${line}` : 'start end')
  .concat(home ? 'home yes' : 'home no', `mac ${mac}`,
    ...(files ? [`files ${files}`] : []),
    ...(booted ? [`running start ${booted}`] : []), ...(home ? ['installed yes'] : []),
    ...(home && requested ? [`requested ${level} 1765000000`, `done ${done}`, 'failures 0',
      `started ${started ? 'yes' : 'no'}`, ...(screen ? [title, text] : [])] : []), ...(live ? ['live yes'] : []),
    'state complete')
  .join('\n')

const RUNNING = answer()
const SET = answer({done: 'check fetch boot-settings', start: STOCK, runlevel: 1})
const GONE = answer({home: false, start: STOCK, runlevel: 1})
const STOPPED = answer({live: false, title: 'Uninstall stopped',
  text: 'A Fetch recording is missing. Don\'t unplug the box. Plug in a network cable.'})

const follow = async ({answers = [], banner = 'freetvbox-0001 login:', installed = () => false, onWifi = () => false,
  state = {rootPassword: 'secret', wifiMac: WIFI}, shellMac = MAC, ...options} = {}) => {
  const clock = {at: 0}
  const seen = {passwords: [], details: [], stages: []}
  const next = () => (answers.length > 1 ? answers.shift() : answers[0])
  const result = await followUninstall({mac: MAC, hosts: [HOST], now: () => clock.at,
    pause: async (ms) => { clock.at += ms },
    loadState: async () => state,
    status: async () => (installed(clock.at) ? {mac: MAC} : null),
    find: async () => [],
    onWifi: async () => onWifi(clock.at),
    onDetail: (text) => seen.details.push(text),
    onStage: (stage) => seen.stages.push(stage),
    open: async ({password, passwordFor}) => {
      seen.passwords.push(password ?? await passwordFor(banner))
      if (!answers[0]) {
        next()
        throw new Error('no answer')
      }
      return {close: () => {}, run: async (command) => {
        if (command === 'cat /sys/class/net/eth0/address') return {output: `${shellMac}\n`}
        const output = next()
        if (!output) throw new Error('lost')
        return {output}
      }}
    }, ...options})
  return {result, seen, at: clock.at}
}

const FETCH_BY_CABLE = {outcome: 'fetch', by: 'cable', filesStay: null, proof: {mac: MAC, by: 'cable'}}

test('cable: the box is set to start Fetch and its Freetvbox folder is gone', async () => {
  const {result, seen} = await follow({answers: [null, RUNNING, SET, GONE]})
  assert.deepEqual(result, FETCH_BY_CABLE)
  assert.deepEqual(seen.stages, ['fetch'])
  assert.ok(seen.details.includes('Deleting Freetvbox files'))
  assert.ok(seen.passwords.every((password) => password === 'secret'))
})

test('a request that waits on a box that never starts Freetvbox ends the wait at once, and a normal one does not', async () => {
  const waiting = (booted) => answer({started: false, live: false, booted})
  const {result, at: after} = await follow({answers: [waiting('rw runlevel=4 HYBROAD_SECURE_BOOT')]})
  assert.equal(result.outcome, 'stopped')
  assert.ok(after < 30000, `${after} ms`)
  assert.equal((await follow({answers: [waiting(`rw runlevel=4 ${STOCK}`)]})).result.outcome, 'silent')
})

test('cable: the box restarts after the start setting was read', async () => {
  const {result} = await follow({answers: [RUNNING, SET, null]})
  assert.deepEqual(result, FETCH_BY_CABLE)
})

test('a box that goes quiet before the start setting was read is no proof', async () => {
  const {result, at} = await follow({answers: [RUNNING, RUNNING, null]})
  assert.deepEqual(result, {outcome: 'silent'})
  assert.ok(at >= NO_REPLY_MS)
})

test('half a start setting is no proof', async () => {
  const half = [
    answer({done: 'boot-settings', start: STOCK, runlevel: 1, second: {start: INSTALLED, runlevel: 1}}),
    answer({done: 'boot-settings', start: STOCK, runlevel: 4}),
    answer({home: false, start: '', runlevel: 1}),
  ]
  for (const text of half) {
    assert.equal(isSetForFetch(parseWatch(text)), false)
    assert.equal((await follow({answers: [text, null]})).result.outcome, 'silent')
  }
  assert.equal(isSetForFetch(parseWatch('state complete')), false)
  assert.equal(parseWatch(''), null)
})

test('a stopped uninstall is told apart, also when the start setting is already changed',
  async () => {
    const {result} = await follow({answers: [RUNNING, STOPPED]})
    assert.deepEqual(result, {outcome: 'stopped', level: 'a', reason: 'A Fetch recording is missing.'})
    const late = answer({done: 'boot-settings', start: STOCK, runlevel: 1, live: false})
    assert.equal((await follow({answers: [late]})).result.outcome, 'stopped')
  })

test('the answer of another box proves nothing', async () => {
  const other = await follow({answers: [GONE], shellMac: '0c:56:5c:00:00:02'})
  assert.equal(other.result.outcome, 'silent')
})

test('the password goes only to the telnet name of that box', async () => {
  for (const banner of ['freetvbox login:', 'freetvbox-0002 login:', 'fetch login:', '', null]) {
    const {seen} = await follow({answers: [null], banner})
    assert.ok(seen.passwords.length && seen.passwords.every((password) => password === null),
      String(banner))
  }
  const own = await follow({answers: [GONE]})
  assert.deepEqual(own.seen.passwords, ['secret'])
})

test('a name from the network that is no MAC address is never used', async () => {
  const {result, seen} = await follow({answers: [GONE], mac: '../../../../.ssh',
    loadState: async () => assert.fail('it read a file')})
  assert.deepEqual([result, seen.passwords], [{outcome: 'silent'}, []])
})

test('Wi-Fi: two checks a minute apart prove it', async () => {
  const {result, at} = await follow({onWifi: (time) => time > 200000})
  assert.deepEqual(result, {outcome: 'fetch', by: 'wifi', filesStay: null, proof: {mac: MAC, by: 'wifi'}})
  assert.ok(at >= 260000)
})

test('Wi-Fi: one good check, or two with a miss between, prove nothing', async () => {
  const minutes = []
  const {result} = await follow({onWifi: (time) => {
    minutes.push(time)
    return minutes.length % 2 === 1
  }})
  assert.equal(result.outcome, 'silent')
  assert.ok(minutes.every((time, index) => index === 0 || time - minutes[index - 1] >= 60000))
  assert.equal((await follow({state: {rootPassword: 'secret'}, onWifi: () => true})).result.outcome,
    'silent')
})

test('Freetvbox that starts again means that the uninstall did not run', async () => {
  const back = await follow({installed: (time) => time < 5000 || time > 60000})
  assert.equal(back.result.outcome, 'freetvbox')
  assert.ok(back.at < 70000)
  const never = await follow({installed: () => true})
  assert.equal(never.result.outcome, 'freetvbox')
  assert.ok(never.at >= NO_REPLY_MS)
})

test('one missed answer before the restart is not a restart', async () => {
  const {result} = await follow({answers: [null], installed: (time) => time < 30000 && time !== 3000,
    onWifi: (time) => time > 100000})
  assert.equal(result.outcome, 'fetch')
})

const read = (box, {seconds = 0} = {}) => {
  const command = watchCommand({seconds})
    .replace(/\/dev\/mmcblk0p([12])/g, (_, copy) => box[`p${copy}`])
    .replace(/(?<![\w.$])\/(root\/freetvbox|tmp\/sda1|proc\/|sys\/)/g, `${box.root}/$1`)
  return parseWatch(spawnSync('sh', ['-c', command], {encoding: 'utf8', env: box.environment}).stdout)
}

test('the real uninstall script: no proof before the start setting, proof after it', () => {
  const box = makeBox()
  write(box.root, 'sys/class/net/eth0/address', `${MAC}\n`)
  write(box.root, 'proc/1/cmdline', 'init\0')
  write(box.root, 'proc/mounts', `/dev/sda1 ${at(box, 'tmp/sda1')} xfs rw 0 0\n`)
  assert.equal(isSetForFetch(read(box)), false)
  requestOk(box, 'a')
  assert.equal(isSetForFetch(read(box)), false)
  boot(box, {UNINSTALL_STOP_AFTER: 'splash'})
  const before = read(box)
  assert.equal(before.home && !isSetForFetch(before) && before.mac === MAC, true)
  boot(box, {UNINSTALL_STOP_AFTER: 'boot-settings'})
  const after = read(box)
  assert.ok(isSetForFetch(after) && after.done.includes('boot-settings') && after.home)
  const waits = at(box, 'waits')
  writeTool(box.tools, 'sleep', `echo wait >> '${waits}'`)
  read(box, {seconds: 5})
  assert.equal(fs.existsSync(waits), false)
  box.sh(['run'])
  const last = read(box)
  assert.ok(isSetForFetch(last) && !last.home)
  assert.equal(last.filesStay, false)
  assert.equal(fs.existsSync(at(box, 'root/freetvbox')), false)
})

test('the real uninstall script: an uninstall that ends in Service Mode is no proof', () => {
  const box = makeBox()
  write(box.root, 'sys/class/net/eth0/address', `${MAC}\n`)
  requestOk(box, 'c')
  boot(box)
  assert.equal(isSetForFetch(read(box)), false)
})

test('no screen text yet shows nothing, never a word of the reader', () => {
  for (const live of [true, false]) {
    assert.equal(parseWatch(answer({screen: false, live})).detail, null)
  }
  assert.equal(parseWatch(RUNNING.replace('state complete', '')), null)
})

test('a box that answers but no longer uninstalls does not hold the app for ever', async () => {
  const idle = answer({requested: false, live: false})
  const {result, at: end} = await follow({answers: [RUNNING, idle]})
  assert.equal(result.outcome, 'silent')
  assert.ok(end < NO_REPLY_MS + 60000)
  const back = await follow({answers: [RUNNING, idle], installed: (time) => time > 60000})
  assert.equal(back.result.outcome, 'freetvbox')
})

test('an uninstall with no progress for half an hour ends the wait', async () => {
  const {result, at: end} = await follow({answers: [RUNNING]})
  assert.equal(result.outcome, 'silent')
  assert.ok(end > 1800000 && end < 1800000 + NO_REPLY_MS + 60000)
})

test('the person can stop the wait', async () => {
  let checks = 0
  const {result} = await follow({answers: [RUNNING], isStopped: () => ++checks > 3})
  assert.deepEqual([result.outcome, checks], ['silent', 4])
})

test('a box in Service Mode is told, with no proof', async () => {
  const {result} = await follow({answers: [answer({home: false, start: STOCK, runlevel: 4})]})
  assert.deepEqual(result, {outcome: 'service-mode'})
})

test('files that the box could not delete are told', async () => {
  const outcome = async (...answers) => (await follow({answers})).result.filesStay
  assert.equal(await outcome(answer({home: false, start: STOCK, runlevel: 1, files: 'yes'})), true)
  assert.equal(await outcome(answer({home: false, start: STOCK, runlevel: 1, files: 'no'})), false)
  assert.equal(await outcome(answer({files: 'yes'}), GONE), true)
})

test('a stop before the restart does not say that Freetvbox started again', async () => {
  const stops = [false, false, false]
  const {result} = await follow({answers: [null], installed: () => true,
    isStopped: () => stops.shift() ?? true})
  assert.deepEqual(result, {outcome: 'silent'})
})
