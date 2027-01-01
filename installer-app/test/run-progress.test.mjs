import {test} from 'node:test'
import assert from 'node:assert/strict'
import {createNameQueue, cutMiddle, isInstallPlan, isSlow, knownShare, liveWords, LONGEST_NAME, planOf, progressAt,
  quietWords, timeWords} from '../src/renderer/run-progress.js'
import {INSTALL_PHASES, UNINSTALL_PHASES, usualMinutes} from '../../installer/src/phases.js'

const install = planOf('install')

test('every step of an install and an uninstall has a usual time, and the install a slow limit', () => {
  assert.equal(install.seconds.length, INSTALL_PHASES.length)
  assert.equal(install.slowSeconds.length, INSTALL_PHASES.length)
  assert.equal(planOf('uninstall').seconds.length, UNINSTALL_PHASES.length)
  install.seconds.forEach((seconds, index) => assert.ok(install.slowSeconds[index] > seconds, index))
  assert.equal(planOf('import'), null)
})

test('the bar follows the bytes of the copy and never goes back', () => {
  const at = (event, before) => progressAt({plan: install, index: 1, event, secondsInPhase: 5, before}).overall
  const half = at({file: 'a', bytes: 5, total: 10})
  assert.ok(half > at({file: 'a', bytes: 1, total: 10}))
  assert.equal(at({file: 'a', bytes: 1, total: 10}, half), half)
})

test('the two passes of the channel search fill one step', () => {
  const looks = (stage, checked, total) => ({kind: 'signal-search', stage, checked, total})
  const shares = [looks('first', 16, 32), looks('first', 32, 32), looks('again', 0, 23),
    looks('again', 23, 23), looks('alone', 0, 2), looks('alone', 2, 2),
    {kind: 'channels', done: 0, total: 5}, {kind: 'channels', done: 5, total: 5}]
    .map((event) => knownShare({index: 4, event}))
  assert.deepEqual(shares, [...shares].sort((a, b) => a - b))
  assert.equal(shares[5], shares[6])
  assert.deepEqual(liveWords({event: {...looks('again', 4, 23), found: 5}}),
    {main: 'Checking the empty frequencies again', side: 'Signal on 5 so far'})
  assert.equal(shares.at(-1), 1)
})

test('a step without news moves by its usual time and never fills', () => {
  const at = (secondsInPhase) => progressAt({plan: install, index: 3, event: null, secondsInPhase}).overall
  assert.ok(at(100) > at(10))
  assert.equal(at(1e6), at(1e5))
  assert.ok(at(1e6) < progressAt({plan: install, index: 4, event: null, secondsInPhase: 0}).overall)
})

test('files copied during another step do not move the bar by their bytes', () => {
  assert.equal(knownShare({index: 3, event: {file: 'a', bytes: 9, total: 10}}), null)
})

test('the time left is in steps of 5 minutes, and only Almost done below 2', () => {
  assert.equal(usualMinutes(), 20)
  assert.equal(timeWords(17 * 60), 'Usually about 15 minutes left')
  assert.equal(timeWords(130), 'Usually about 5 minutes left')
  assert.equal(timeWords(119), 'Almost done')
})

test('a long file name keeps its start and its end', () => {
  const name = 'freetvbox/freetvbox-games/pictures/racer/coast-road-in-the-evening.kit'
  const cut = cutMiddle(name)
  assert.equal(cut.length, LONGEST_NAME)
  assert.match(cut, /^freetvbox\/.*….*evening\.kit$/)
  assert.equal(cutMiddle('boot.sh'), 'boot.sh')
})

test('the live line has the file and the megabytes, or the channels', () => {
  assert.deepEqual(liveWords({event: {file: '/tmp/sda1/freetvbox/freetvboxd', bytes: 4e6, total: 17e6}}),
    {main: 'freetvbox/freetvboxd', side: '4 of 17 MB'})
  assert.deepEqual(liveWords({event: {kind: 'signal-search', stage: 'first', checked: 6, total: 32, found: 2}}),
    {main: 'Frequency 6 of 32', side: 'Signal on 2 so far'})
  assert.deepEqual(liveWords({event: {kind: 'channels', done: 1, total: 5, channels: ['Example TV']},
    channel: 'Example TV'}), {main: 'Found Example TV', side: '1 channel so far'})
})

test('names of channels come one at a time, and the last one stays', () => {
  const queue = createNameQueue()
  assert.equal(queue.next(), null)
  queue.add(['A', 'B'])
  queue.add(['A', 'B', 'C'])
  assert.deepEqual([queue.next(), queue.next(), queue.next(), queue.next()], ['A', 'B', 'C', 'C'])
})

test('a quiet step says so after 20 seconds, and a slow one has a limit', () => {
  assert.equal(quietWords({quietSeconds: 19, secondsInPhase: 19}), '')
  assert.equal(quietWords({quietSeconds: 25, secondsInPhase: 25}), 'Still working')
  assert.equal(quietWords({quietSeconds: 25, secondsInPhase: 125}), 'Still working, 2 minutes on this step')
  assert.equal(isSlow({plan: install, index: 7, secondsInPhase: 151}), true)
  assert.equal(isSlow({plan: install, index: 4, secondsInPhase: 300}), false)
})

test('an install without TV channels has its own times, and its bar never stands past the end', () => {
  const plan = planOf('install', {skipsTv: true})
  assert.equal(plan.seconds.length, INSTALL_PHASES.length)
  assert.deepEqual([usualMinutes(plan.seconds), plan.seconds[4], plan.seconds[5]], [10, 0, 0])
  assert.equal(isInstallPlan(plan) && isInstallPlan(install), true)
  assert.equal(isInstallPlan(planOf('uninstall')), false)
  assert.ok(progressAt({plan, index: 7, event: null, secondsInPhase: 0}).overall < 1)
})
