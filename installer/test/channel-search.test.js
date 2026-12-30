import {test} from 'node:test'
import assert from 'node:assert/strict'
import {findSignals} from '../src/weak-channels.js'
import {frequencyPlan} from '../src/regions.js'
import {pretendTuners} from './pretend-tuners.js'

const plan = frequencyPlan('au')
const SYDNEY = {177.5: {}, 184.5: {}, 191.5: {}, 219.5: {}, 226.5: {}}

const search = async ({tuners = 4, ...options}) => {
  const {box, readers} = pretendTuners(options)
  const events = []
  const result = await findSignals({plan, tuners, ...readers, onProgress: (event) =>
    events.push(event)})
  return {box, events, ...result, inMegahertz: result.frequencies.map((hertz) => hertz / 1e6),
    weakInMegahertz: result.weakFrequencies.map((hertz) => hertz / 1e6)}
}

const oneByOne = async (options) => search({...options, tuners: 1})

test('a good area gives the same frequencies as one tuner, in under half the time', async () => {
  const before = await oneByOne({signals: SYDNEY})
  const after = await search({signals: SYDNEY})
  assert.deepEqual(after.inMegahertz, [177.5, 184.5, 191.5, 219.5, 226.5])
  assert.deepEqual(after.frequencies, before.frequencies)
  assert.deepEqual(after.weakFrequencies, [])
  assert.ok(after.box.seconds < before.box.seconds / 1.8, `${after.box.seconds} s after`)
})

test('each command asks four different tuners, and each frequency is asked on two', async () => {
  const {box} = await search({signals: SYDNEY})
  const tunersOf = new Map()
  for (const asked of box.asked) {
    assert.equal(new Set(asked.map(({tuner}) => tuner)).size, asked.length)
    for (const {frequency, tuner} of asked) {
      tunersOf.set(frequency, [...tunersOf.get(frequency) || [], tuner])
    }
  }
  const missing = plan.map(({frequency}) => frequency).filter((hertz) => !SYDNEY[hertz / 1e6])
  assert.equal(missing.length, 27)
  for (const frequency of missing) assert.equal(new Set(tunersOf.get(frequency)).size, 2)
})

test('weak, late and mixed signals are all found, and weak ones are judged alone', async () => {
  const signals = {...SYDNEY, 205.625: {lockSeconds: 8.9}, 536.5: {strength: 31, errors: 40},
    571.5: {strength: 44}, 599.5: {lockSeconds: 9, errors: 3}, 690.5: {}}
  const before = await oneByOne({signals})
  const after = await search({signals})
  assert.deepEqual(after.frequencies, before.frequencies)
  assert.deepEqual(after.weakFrequencies, before.weakFrequencies)
  assert.deepEqual(after.weakInMegahertz, [536.5, 599.5])
  assert.deepEqual([after.faintFrequencies, before.faintFrequencies], [[571.5e6], [571.5e6]])
  const alone = after.box.asked.filter((asked) => asked.length === 1).map(([one]) => one.frequency)
  assert.deepEqual(new Set(alone), new Set([536.5e6, 571.5e6, 599.5e6]))
})

test('a frequency with half a lock is searched 125 kHz beside its centre too', async () => {
  const after = await search({signals: {...SYDNEY, 205.75: {}}, halfLocks: [205.625, 529.5]})
  assert.deepEqual(after.inMegahertz, [177.5, 184.5, 191.5, 219.5, 226.5, 205.75])
  assert.deepEqual(after.tunings.at(-1), {frequency: 205750000, bandwidth: 7})
  assert.deepEqual(after.unchecked, [])
  const plain = await search({signals: SYDNEY})
  assert.equal(after.box.commands - plain.box.commands, 1)
  const crowded = await search({signals: SYDNEY, halfLocks: plan.map(({frequency}) => frequency / 1e6)})
  assert.equal(crowded.box.commands - plain.box.commands, 3)
})

test('errors that come only beside other tuners do not make a frequency weak', async () => {
  const after = await search({signals: {...SYDNEY, 536.5: {errors: [25, 0]}}})
  assert.deepEqual(after.weakFrequencies, [])
  assert.ok(after.inMegahertz.includes(536.5))
})

test('a tuner that hears nothing loses no frequency', async () => {
  for (const deaf of [1, 2, 3, 4]) {
    const after = await search({signals: {...SYDNEY, 536.5: {}, 543.5: {}, 550.5: {}, 557.5: {}},
      deaf: [deaf]})
    assert.deepEqual(after.inMegahertz,
      [177.5, 184.5, 191.5, 219.5, 226.5, 536.5, 543.5, 550.5, 557.5], `tuner ${deaf}`)
  }
})

test('a tuner that somebody uses leaves no frequency unchecked', async () => {
  const after = await search({signals: SYDNEY, taken: [3]})
  assert.deepEqual(after.inMegahertz, [177.5, 184.5, 191.5, 219.5, 226.5])
  assert.deepEqual(after.unchecked, [])
})

test('a weak frequency that loses its lock when it is judged stays in the weak list', async () => {
  const after = await search({signals: {...SYDNEY, 529.5: {strength: 30, errors: 3, onlyOnTuner: 1}}})
  assert.ok(after.weakInMegahertz.includes(529.5))
  const lost = await findSignals({plan: plan.slice(0, 2), tuners: 2,
    readAll: async (tunings) => tunings.map(({frequency}) => ({frequency, locked: true,
      weak: true})), read: async () => ({locked: false, weak: false})})
  assert.deepEqual(lost.weakFrequencies, [177500000, 184500000])
})

test('busy tuners are asked again one by one', async () => {
  const after = await search({signals: SYDNEY, busyRounds: 3})
  assert.deepEqual(after.inMegahertz, [177.5, 184.5, 191.5, 219.5, 226.5])
  assert.deepEqual(after.unchecked, [])
})

test('a search that is cut and starts again reads every frequency from the start', async () => {
  const cut = await search({signals: SYDNEY, cutAfter: 5})
  const again = await search({signals: SYDNEY})
  assert.ok(cut.frequencies.length <= again.frequencies.length)
  assert.equal(again.box.asked.flat().filter(({frequency}) => frequency === 177500000).length, 1)
  assert.deepEqual(again.inMegahertz, [177.5, 184.5, 191.5, 219.5, 226.5])
})

test('no aerial gives no frequency after two looks at each', async () => {
  const after = await search({signals: {}})
  assert.deepEqual([after.frequencies, after.unchecked], [[], []])
  assert.equal(after.box.asked.flat().length, plan.length * 2)
})

test('each event names the frequencies, the count and the signals so far', async () => {
  const {events} = await search({signals: SYDNEY})
  assert.deepEqual(events[0], {stage: 'first', checked: 0, total: 32, found: 0,
    frequencies: [177500000, 184500000, 191500000, 198500000]})
  assert.deepEqual([events[1].checked, events[1].found], [4, 3])
  const last = events.at(-1)
  assert.deepEqual([last.stage, last.checked, last.total, last.found], ['again', 27, 27, 5])
})

const POOR_TUNER = {177.5: {}, 184.5: {}, 191.5: {}, 219.5: {}, 226.5: {}, 536.5: {}, 543.5: {},
  550.5: {}, 557.5: {}}

const searchWithEmptyRounds = async ({emptyRounds = [], tuners = 4, ...world}) => {
  const {readers} = pretendTuners({signals: POOR_TUNER, ...world})
  let round = 0
  const {frequencies} = await findSignals({plan, tuners, read: readers.read, pause: async () => {},
    readAll: async (tunings) => emptyRounds.includes(++round) ? [] : readers.readAll(tunings)})
  return frequencies
}

test('a poor tuner and a busy moment together lose no frequency that one tuner finds', async () => {
  const cases = [{deaf: [2], emptyRounds: [4, 5]}, {deaf: [3], emptyRounds: [4, 5]},
    {deaf: [4], emptyRounds: [4, 5]}, {deaf: [3], emptyRounds: [9, 10]}, {deaf: [2], taken: [3]}]
  for (const world of cases) {
    assert.deepEqual(await searchWithEmptyRounds(world),
      await searchWithEmptyRounds({deaf: world.deaf, tuners: 1}), JSON.stringify(world))
  }
})

test('one busy moment is asked again after a wait, and the fast search goes on', async () => {
  const {readers} = pretendTuners({signals: POOR_TUNER})
  const waits = []
  let round = 0
  await findSignals({plan, tuners: 4, pause: async (ms) => waits.push(ms),
    read: async () => { throw new Error('asked one by one') },
    readAll: async (tunings) => ++round === 1 ? [] : readers.readAll(tunings)})
  assert.deepEqual(waits, [11000])
})

test('tuners that fail at once are not reported as an area with no signal', async () => {
  const broken = await search({signals: SYDNEY, broken: true})
  assert.deepEqual(broken.frequencies, [])
  assert.equal(broken.tunersFailed, true)
  assert.equal((await oneByOne({signals: SYDNEY, broken: true})).tunersFailed, true)
  assert.equal((await search({signals: {}})).tunersFailed, false)
  assert.equal((await oneByOne({signals: {}})).tunersFailed, false)
  assert.equal((await search({signals: SYDNEY})).tunersFailed, false)
})
