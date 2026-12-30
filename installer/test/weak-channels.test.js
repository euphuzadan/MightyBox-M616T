import {test} from 'node:test'
import assert from 'node:assert/strict'
import {findSignals, readSignal, isWeakReading, faintChannelsNotice,
  weakChannelsNotice} from '../src/weak-channels.js'

const NEXT_STEP = 'After you fix the aerial, choose Settings › Channels › Add channels › Scan for ' +
  'channels on the TV.'

const signalFrom = async (boxReplies, networkReplies = []) => {
  const asked = []
  const shell = {run: async (command) => {
    asked.push(command.split(' ').at(-1))
    const reply = boxReplies.length ? boxReplies.shift() : 'no shell'
    if (reply === 'no shell') throw new Error('The shell closed')
    return {code: 0, output: reply === 'busy' ? 'All tuners busy\n' : JSON.stringify(reply)}
  }}
  const fetchReply = async (url) => {
    asked.push(url)
    const reply = networkReplies.shift()
    if (!reply) throw new Error('socket hang up')
    if (reply === 'busy') return {status: 503, text: async () => 'All tuners busy\n'}
    return {status: 200, text: async () => JSON.stringify(reply)}
  }
  const signal = await readSignal({shell, address: 'box', frequency: 536500000, bandwidth: 7,
    fetchReply, pause: async () => {}})
  return {...signal, asked}
}

const locked = (strength, errors) => ({locked: true, strength, errors})

test('weak means below 50%, any errors, or a stream that cannot be read', () => {
  assert.equal(isWeakReading({...locked(49, 0), sampled: true}), true)
  assert.equal(isWeakReading({...locked(50, 0), sampled: true}), false)
  assert.equal(isWeakReading({...locked(94, 1), sampled: true}), true)
  assert.equal(isWeakReading({...locked(94), sampled: true}), true)
})

test('a reading with no strength or no lock is never weak', () => {
  assert.equal(isWeakReading({locked: true, sampled: true}), false)
  assert.equal(isWeakReading({locked: false, strength: 3, sampled: true}), false)
})

test('the reading comes from the box itself, and a strong frequency is read once', async () => {
  const {asked, weak} = await signalFrom([locked(94, 0)])
  assert.equal(weak, false)
  assert.deepEqual(asked, ['http://127.0.0.1:9990/lock/536500000/7'])
})

test('one burst of errors does not skip a group, and two weak readings do', async () => {
  assert.equal((await signalFrom([locked(94, 56), locked(94, 0)])).weak, false)
  assert.equal((await signalFrom([locked(38, 6), locked(39, 9)])).weak, true)
})

test('three clean samples let a weak group in, and it keeps its mark', async () => {
  const clean = await signalFrom([locked(42, 0), locked(41, 0), locked(43, 0)])
  assert.deepEqual([clean.weak, clean.faint, clean.strength], [false, true, 43])
  assert.equal(clean.asked.length, 3)
  const late = await signalFrom([locked(42, 0), locked(41, 0), locked(42, 3)])
  assert.deepEqual([late.weak, late.faint, late.errors], [true, false, 3])
  const early = await signalFrom([locked(42, 3), locked(41, 0)])
  assert.deepEqual([early.weak, early.asked.length], [true, 2])
  const lost = await signalFrom([locked(42, 0), locked(41, 0), {locked: false}])
  assert.deepEqual([lost.locked, lost.weak], [true, true])
  const taken = await signalFrom([locked(42, 0), locked(41, 0), ...Array(15).fill('busy')])
  assert.equal(taken.busy, true)
})

test('the search lists the clean weak groups apart from the weak ones', async () => {
  const found = await searchWith({177.5: [{locked: true, weak: false}],
    184.5: [{locked: true, weak: false, faint: true}], 191.5: [{locked: true, weak: true}]})
  assert.deepEqual([found.weakFrequencies, found.faintFrequencies], [[191500000], [184500000]])
})

test('a busy box is asked again', async () => {
  assert.equal((await signalFrom(['busy', 'busy', locked(94, 0)])).locked, true)
})

test('with no shell, the network reading judges on strength alone', async () => {
  const strong = await signalFrom([], ['busy', locked(94)])
  assert.deepEqual([strong.locked, strong.weak], [true, false])
  assert.equal(strong.asked.at(-1), 'http://box:9990/lock/536500000/7')
  const weak = await signalFrom([], [locked(38), locked(39)])
  assert.deepEqual([weak.locked, weak.weak], [true, true])
  assert.equal((await signalFrom([])).locked, false)
})

test('a box that stays busy is unchecked, never without a signal', async () => {
  const always = Array(40).fill('busy')
  const first = await signalFrom([...always])
  assert.deepEqual([first.locked, first.busy], [false, true])
  assert.equal(first.asked.length, 15)
  const second = await signalFrom([locked(94, 56), ...always])
  assert.equal(second.busy, true)
  const network = await signalFrom([], [...always])
  assert.equal(network.busy, true)
})

const plan = [177.5, 184.5, 191.5].map((mhz) => ({frequency: mhz * 1e6, bandwidth: 7}))

const searchWith = (signals) => findSignals({plan, read: async ({frequency}) =>
  signals[frequency / 1e6].shift()})

const BUSY_SIGNAL = {locked: false, weak: false, busy: true}

test('a frequency that was busy is checked again after the others', async () => {
  const found = await searchWith({177.5: [BUSY_SIGNAL, {locked: true, weak: false}],
    184.5: [{locked: false, weak: false}], 191.5: [{locked: true, weak: true}]})
  assert.deepEqual(found, {tunings: [plan[0], plan[2]], frequencies: [177500000, 191500000], weakFrequencies: [191500000],
    faintFrequencies: [],     unchecked: [], tunersFailed: false})
})

test('a frequency that is busy twice is reported, not dropped', async () => {
  const found = await searchWith({177.5: [BUSY_SIGNAL, BUSY_SIGNAL],
    184.5: [{locked: false, weak: false}], 191.5: [{locked: true, weak: false}]})
  assert.deepEqual(found.unchecked, [plan[0]])
  assert.deepEqual(found.frequencies, [191500000])
})

test('the notice counts the skipped channels', () => {
  assert.equal(weakChannelsNotice([]), '')
  assert.equal(weakChannelsNotice([{name: 'SBS', channels: 4}]),
    `SBS has a weak signal, so its 4 channels were skipped. ${NEXT_STEP}`)
  assert.equal(weakChannelsNotice([{name: 'C44', channels: 1}]),
    `C44 has a weak signal, so it was skipped. ${NEXT_STEP}`)
  assert.equal(weakChannelsNotice([{name: 'SBS', channels: 4}, {name: 'C44', channels: 1}]),
    `SBS and C44 have a weak signal, so their 5 channels were skipped. ${NEXT_STEP}`)
})

test('the notice for a clean weak group says that the picture may break up', () => {
  assert.equal(faintChannelsNotice([]), '')
  assert.equal(faintChannelsNotice([{name: 'SBS', channels: 4}]),
    'SBS has a weak signal, so the picture may break up.')
  assert.equal(faintChannelsNotice([{name: 'SBS', channels: 4}, {name: 'C44', channels: 1}]),
    'SBS and C44 have a weak signal, so the picture may break up.')
  assert.equal(faintChannelsNotice([{frequency: 536500000, channels: 0}]),
    'The channels on 536.5 MHz have a weak signal, so the picture may break up.')
})

test('the notice names the frequency when a group has no channel names', () => {
  assert.equal(weakChannelsNotice([{frequency: 536500000, channels: 0}]),
    `The channels on 536.5 MHz have a weak signal, so they were skipped. ${NEXT_STEP}`)
  assert.equal(weakChannelsNotice([{name: 'SBS', channels: 4}, {frequency: 205625000,
    channels: 0}]), `SBS and the channels on 205.625 MHz have a weak signal, so they were ` +
    `skipped. ${NEXT_STEP}`)
})
