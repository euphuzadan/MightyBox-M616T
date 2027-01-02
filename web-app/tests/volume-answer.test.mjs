import {test} from 'node:test'
import assert from 'node:assert/strict'
import {ANSWER_AFTER_MS, ANSWER_TRIES, BURST_GAP_MS, createVolumeAnswer} from '../web/volume-answer.js'

const pretendPage = (answers) => {
  const seen = {asked: 0, told: 0, timers: new Map(), delays: []}
  let id = 0
  const tapKey = createVolumeAnswer({
    ask: async () => {
      seen.asked += 1
      const answer = answers[Math.min(seen.asked, answers.length) - 1]
      if (answer === 'offline') throw new Error('offline')
      return answer
    },
    tell: () => { seen.told += 1 },
    wait: (run, delay) => {
      seen.timers.set(++id, run)
      seen.delays.push(delay)
      return id
    },
  })
  const passTime = async () => {
    const due = [...seen.timers.values()]
    seen.timers.clear()
    for (const run of due) await run()
  }
  const noteTap = (key, sent = true) => tapKey(key, async () => sent)
  return {seen, noteTap, passTime}
}

test('a tap asks nothing until the TV had its second', async () => {
  const {seen, noteTap, passTime} = pretendPage(['refused'])
  await noteTap('volup')
  assert.deepEqual([seen.asked, seen.delays], [0, [ANSWER_AFTER_MS]])
  await passTime()
  assert.deepEqual([seen.asked, seen.told], [1, 1])
})

test('only the newest of many quick taps asks, and the refusal shows once', async () => {
  const {seen, noteTap, passTime} = pretendPage(['refused'])
  await Promise.all(Array.from({length: 8}, () => noteTap('volup')))
  assert.equal(seen.timers.size, 1)
  await passTime()
  assert.deepEqual([seen.asked, seen.told], [1, 1])
})

test('other keys ask nothing', async () => {
  const {seen, noteTap, passTime} = pretendPage(['refused'])
  for (const key of ['ok', 'up', 'power']) await noteTap(key)
  await passTime()
  assert.deepEqual([seen.asked, seen.told], [0, 0])
})

test('a TV that takes the key, and a phone with no connection, show nothing', async () => {
  for (const answer of ['sent', 'box', 'offline']) {
    const {seen, noteTap, passTime} = pretendPage([answer])
    await noteTap('mute')
    await passTime()
    assert.deepEqual([seen.asked, seen.told, seen.timers.size], [1, 0, 0], answer)
  }
})

test('a key that still waits is looked at again, a few times only', async () => {
  const late = pretendPage(['waiting', 'refused'])
  await late.noteTap('mute')
  await late.passTime()
  await late.passTime()
  assert.equal(late.seen.told, 1)
  const never = pretendPage(['waiting'])
  await never.noteTap('mute')
  for (let round = 0; round < 10; round += 1) await never.passTime()
  assert.deepEqual([never.seen.asked, never.seen.told], [ANSWER_TRIES, 0])
})

test('a tap while an answer is on its way keeps the answer, and it shows once', async () => {
  let reply
  let told = 0
  const timers = []
  const tapKey = createVolumeAnswer({ask: () => new Promise((resolve) => { reply = resolve }),
    tell: () => { told += 1 }, wait: (run) => timers.push(run)})
  await tapKey('mute', async () => true)
  const looking = timers[0]()
  await tapKey('mute', async () => true)
  reply('refused')
  await looking
  assert.deepEqual([told, timers.length], [1, 1])
})

test('a tap that the box refused already is not asked about, also not for an older tap', async () => {
  const {seen, noteTap, passTime} = pretendPage(['unavailable'])
  await noteTap('volup')
  await noteTap('volup', false)
  await passTime()
  assert.deepEqual([seen.asked, seen.told], [0, 0])
})

const TV_ANSWER_MS = 300
const BOX_REMEMBERS_MS = 2000
const FIRST_MESSAGE_LIMIT_MS = 2000

const pretendEvening = async ({taps, refuses, firstRefused = 0, askMs = 50, until = 30000}) => {
  let clock = 0
  const events = []
  const at = (time, run) => events.push({time, run})
  const settle = () => new Promise((resolve) => setImmediate(resolve))
  const pressed = []
  const told = []
  const answerNow = () => {
    const known = pressed.filter((time, index) => refuses && index >= firstRefused &&
      time + TV_ANSWER_MS <= clock && time + TV_ANSWER_MS > clock - BOX_REMEMBERS_MS)
    if (known.length) return 'refused'
    return clock - pressed.at(-1) < 1000 ? 'waiting' : 'sent'
  }
  const tapKey = createVolumeAnswer({
    ask: () => new Promise((resolve) => at(clock + askMs, () => resolve(answerNow()))),
    tell: () => told.push(clock),
    wait: (run, delay) => at(clock + delay, run),
    now: () => clock,
  })
  for (const {time, key} of taps) {
    at(time, () => tapKey(key, async () => pressed.push(clock)))
  }
  while (events.length) {
    events.sort((a, b) => a.time - b.time)
    const {time, run} = events.shift()
    if (time > until) break
    clock = time
    run()
    await settle()
  }
  return told
}

const tapsEvery = (gap, count, {key = 'volup', from = 0} = {}) =>
  Array.from({length: count}, (_, index) => ({time: from + index * gap, key}))

test('the message shows within two seconds while the person goes on tapping, once', async () => {
  for (const key of ['volup', 'voldown', 'mute']) {
    for (const gap of [120, 300, 700, 1000, 1500, 3000]) {
      const told = await pretendEvening({taps: tapsEvery(gap, 9, {key}), refuses: true})
      assert.equal(told.length, 1, `${key} every ${gap} ms`)
      assert.ok(told[0] <= FIRST_MESSAGE_LIMIT_MS, `${key} every ${gap} ms: ${told[0]}`)
    }
  }
})

test('a refusal that starts in the middle of the taps shows within two seconds', async () => {
  for (const gap of [120, 300, 700, 1500]) {
    const told = await pretendEvening({taps: tapsEvery(gap, 12), refuses: true, firstRefused: 4})
    assert.equal(told.length, 1, `every ${gap} ms`)
    assert.ok(told[0] - 4 * gap <= FIRST_MESSAGE_LIMIT_MS, `every ${gap} ms: ${told[0]}`)
  }
})

test('a TV that takes the keys shows nothing at any speed', async () => {
  for (const gap of [120, 300, 700, 1000, 1500, 3000, 5000]) {
    assert.deepEqual(await pretendEvening({taps: tapsEvery(gap, 12), refuses: false}), [],
      `every ${gap} ms`)
  }
})

test('taps after a pause show the message again', async () => {
  const taps = [...tapsEvery(300, 5), ...tapsEvery(300, 5, {from: 1200 + BURST_GAP_MS})]
  assert.equal((await pretendEvening({taps, refuses: true})).length, 2)
})

test('a tap that did not reach the box does not hide the refusal of the next one', async () => {
  const {seen, noteTap, passTime} = pretendPage(['refused'])
  await noteTap('volup', false)
  await noteTap('volup')
  await passTime()
  assert.deepEqual([seen.asked, seen.told], [1, 1])
})
