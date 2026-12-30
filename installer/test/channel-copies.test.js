import {test} from 'node:test'
import assert from 'node:assert/strict'
import {bestCopy, copiesOf, isPoorCopy, measureCopies, scanRecord} from '../src/channel-copies.js'
import {pretendTuners} from './pretend-tuners.js'

const copy = ({mhz, strength, bad = 0, errors = bad, rounds = 3, services = 8, isWeak = false}) => ({
  frequency: mhz * 1e6, services, isWeak,
  quality: rounds ? {rounds, badRounds: bad, errors, strength} : undefined})

const best = (...copies) => bestCopy(copies).frequency / 1e6

test('of two clean copies, the clearly stronger one wins in either order', () => {
  const vhf = copy({mhz: 177.5, strength: 90})
  const uhf = copy({mhz: 571.5, strength: 56})
  assert.equal(best(vhf, uhf), 177.5)
  assert.equal(best(uhf, vhf), 177.5)
  assert.equal(best({...uhf, services: 14}, vhf), 177.5)
})

test('one sample with errors does not beat a gap in strength', () => {
  assert.equal(best(copy({mhz: 571.5, strength: 56}),
    copy({mhz: 177.5, strength: 90, bad: 1, errors: 4})), 177.5)
})

test('a copy with errors in most samples loses to a weaker clean one', () => {
  assert.equal(best(copy({mhz: 177.5, strength: 90, bad: 2}), copy({mhz: 571.5, strength: 66})), 571.5)
})

test('when every copy has errors most of the time, the strongest one stays', () => {
  assert.equal(best(copy({mhz: 571.5, strength: 40, bad: 3}),
    copy({mhz: 177.5, strength: 58, bad: 2})), 177.5)
})

test('a clean weak copy never beats a strong one', () => {
  assert.equal(best(copy({mhz: 571.5, strength: 45, services: 14}),
    copy({mhz: 177.5, strength: 54, bad: 1})), 177.5)
  assert.equal(best({...copy({mhz: 571.5, rounds: 0, services: 14}), isFaint: true},
    copy({mhz: 584.5, rounds: 0, services: 4})), 584.5)
})

test('copies of about the same strength go by errors, then channels, then strength', () => {
  assert.equal(best(copy({mhz: 177.5, strength: 92, bad: 1}), copy({mhz: 571.5, strength: 88})), 571.5)
  assert.equal(best(copy({mhz: 177.5, strength: 88, services: 9}), copy({mhz: 571.5, strength: 92})),
    177.5)
  assert.equal(best(copy({mhz: 177.5, strength: 88}), copy({mhz: 571.5, strength: 92})), 571.5)
  assert.equal(best(copy({mhz: 571.5, strength: 90}), copy({mhz: 177.5, strength: 90})), 177.5)
})

test('without a measurement, the first judgement and the channels decide', () => {
  const unread = {rounds: 0, strength: 0}
  assert.equal(best(copy({mhz: 536.5, services: 14, isWeak: true, ...unread}),
    copy({mhz: 184.5, services: 4, ...unread})), 184.5)
  assert.equal(best(copy({mhz: 571.5, ...unread}), copy({mhz: 177.5, ...unread})), 177.5)
})

test('a measurement replaces the first judgement', () => {
  assert.equal(isPoorCopy(copy({mhz: 177.5, strength: 90, isWeak: true})), false)
  assert.equal(isPoorCopy(copy({mhz: 177.5, strength: 49, bad: 1})), true)
  assert.equal(isPoorCopy(copy({mhz: 177.5, strength: 49, rounds: 2})), true)
  assert.equal(isPoorCopy(copy({mhz: 177.5, strength: 49})), false)
  assert.equal(isPoorCopy(copy({mhz: 177.5, strength: 90, bad: 2})), true)
  assert.equal(isPoorCopy(copy({mhz: 177.5, rounds: 0, isWeak: true})), true)
})

const muxAt = ({mhz, tsid, services = 8, result = 1}) => ({onid: 1013, tsid, num_svc: services,
  num_chn: 0, scan_result: result, iptv_url: `http://127.0.0.1:9990/mux/${mhz * 1e6}`})

test('only frequencies that carry the same channels are measured again', () => {
  const muxes = [muxAt({mhz: 571.5, tsid: 504}), muxAt({mhz: 177.5, tsid: 504}),
    muxAt({mhz: 191.5, tsid: 1056}), muxAt({mhz: 226.5, tsid: 504, services: 0, result: 2})]
  assert.deepEqual(copiesOf(muxes), [571.5e6, 177.5e6])
})

test('two frequencies without ids are not copies of each other', () => {
  const unknown = (mhz, ids) => ({...muxAt({mhz, tsid: 0}), onid: 0, ...ids})
  assert.deepEqual(copiesOf([unknown(571.5), unknown(177.5)]), [])
  assert.deepEqual(copiesOf([unknown(571.5, {tsid: 65535}), unknown(177.5, {tsid: 65535})]), [])
})

const tunings = [177.5, 571.5].map((mhz) => ({frequency: mhz * 1e6, bandwidth: 7}))

test('each copy is read three times, on a different tuner each time', async () => {
  const asked = []
  const answers = {177.5: [[94, 0], [92, 0], [93, 0]], 571.5: [[56, 0], [40, 9], [57, 3], [55, 0]]}
  const measured = await measureCopies({tunings, tuners: 4, readAll: async (round) => {
    asked.push(round.map(({frequency, tuner}) => [frequency / 1e6, tuner]))
    return round.map(({frequency}) => {
      const [strength, errors] = answers[frequency / 1e6].shift()
      return {frequency, locked: true, strength, errors, sampled: true}
    })
  }})
  assert.deepEqual(measured.get(177.5e6), {rounds: 3, badRounds: 0, errors: 0, strength: 93})
  assert.deepEqual(measured.get(571.5e6), {rounds: 3, badRounds: 1, errors: 3, strength: 56})
  assert.deepEqual(asked, [[[177.5, 1], [571.5, 2]], [[177.5, 2], [571.5, 3]], [[571.5, 1]],
    [[177.5, 3], [571.5, 4]]])
})

test('errors that come only beside other tuners do not count against a copy', async () => {
  const {readers} = pretendTuners({signals: {177.5: {strength: 90, errors: [25, 0, 25, 0, 25, 0]},
    571.5: {strength: 56}}})
  const measured = await measureCopies({tunings, tuners: 4, readAll: readers.readAll})
  assert.deepEqual(measured.get(177.5e6), {rounds: 3, badRounds: 0, errors: 0, strength: 90})
})

test('a lost signal and a stream that cannot be read are bad samples, a busy tuner is none', async () => {
  const rounds = [[{locked: false}], [{locked: false}], [],
    [{locked: true, strength: 90}], [{locked: true, strength: 90}]]
  const measured = await measureCopies({tunings: tunings.slice(0, 1), tuners: 1,
    readAll: async ([{frequency}]) => rounds.shift()
      .map((reply) => ({frequency, sampled: true, ...reply}))})
  assert.deepEqual(measured.get(177.5e6), {rounds: 2, badRounds: 2, errors: 0, strength: 90})
})

test('the record says for each frequency what the search found and why it was dropped', () => {
  const record = scanRecord({at: 1797849780, plan: [177.5, 571.5, 226.5, 690.5].map((mhz) =>
    ({frequency: mhz * 1e6, bandwidth: 7})),
    readings: new Map([[177.5e6, {locked: true, strength: 90, errors: 0}],
      [571.5e6, {locked: true, strength: 56, errors: 2}], [226.5e6, {locked: true, strength: 80}],
      [690.5e6, {locked: false}]]),
    decisions: [{frequency: 177.5e6, result: 'kept', services: 8},
      {frequency: 571.5e6, result: 'copy', of: 177.5e6, services: 8,
        quality: {rounds: 3, badRounds: 1, errors: 3, strength: 56}},
      {frequency: 226.5e6, result: 'no_data', services: 0}]})
  assert.equal(record.by, 'installer')
  assert.deepEqual(record.frequencies.map(({frequency, result, of}) => [frequency / 1e6, result, of]),
    [[177.5, 'kept', undefined], [571.5, 'copy', 177.5e6], [226.5, 'no_data', undefined],
      [690.5, 'no_signal', undefined]])
  assert.deepEqual(record.frequencies[1].quality, {rounds: 3, badRounds: 1, errors: 3, strength: 56})
})
