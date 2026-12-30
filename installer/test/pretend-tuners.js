import {readSignal, readTogether} from '../src/weak-channels.js'

const NO_LOCK_SECONDS = 9
const SAMPLE_SECONDS = 4

export const pretendTuners = ({signals, halfLocks = [], deaf = [], taken = [], busyRounds = 0, cutAfter = Infinity,
  broken = false}) => {
  const box = {seconds: 0, asked: [], commands: 0}
  let waiting = busyRounds
  const answer = ({frequency, tuner}) => {
    if (broken) return {seconds: 0.02, reply: {tuner, frequency, locked: false, ms: 20, strength: 0}}
    const signal = signals[frequency / 1e6]
    const locks = signal && !deaf.includes(tuner) && lockSecondsOf(signal, tuner) <= NO_LOCK_SECONDS
    if (!locks) return {seconds: NO_LOCK_SECONDS, reply: {tuner, frequency, locked: false,
      ms: NO_LOCK_SECONDS * 1000, strength: 0, ...halfLocks.includes(frequency / 1e6) && {half_lock: true}}}
    return {seconds: lockSecondsOf(signal, tuner) + SAMPLE_SECONDS,
      reply: {tuner, frequency, locked: true, strength: signal.strength ?? 94,
        errors: errorsOf(signal)}}
  }
  const run = async (command) => {
    box.commands += 1
    if (box.commands > cutAfter) throw new Error('The box closed the telnet session.')
    const asked = [...command.matchAll(/\/lock\/(\d+)\/\d+(?:\?tuner=(\d))?/g)]
      .map(([, frequency, tuner]) => ({frequency: Number(frequency), tuner: Number(tuner) || 1}))
    box.asked.push(asked)
    if (waiting > 0) {
      waiting -= 1
      return {code: 0, output: asked.map(() => 'All tuners busy\n').join('')}
    }
    const answers = asked.map((one) => taken.includes(one.tuner)
      ? {seconds: 3, reply: null}
      : answer(one))
    box.seconds += Math.max(...answers.map(({seconds}) => seconds))
    return {code: 0, output: answers.map(({reply}) => reply
      ? `${JSON.stringify(reply)}\n`
      : 'All tuners busy\n').join('')}
  }
  const shell = {run}
  return {box, readers: {
    readAll: (tunings) => readTogether({shell, tunings}),
    read: ({frequency, bandwidth}) => readSignal({shell, address: 'box', frequency, bandwidth,
      fetchReply: async () => { throw new Error('no network') }, pause: async () => {}}),
  }}
}

const lockSecondsOf = ({lockSeconds = 0.5, onlyOnTuner}, tuner) =>
  onlyOnTuner && onlyOnTuner !== tuner ? Infinity : lockSeconds

const errorsOf = ({errors = 0}) => Array.isArray(errors) ? errors.shift() ?? 0 : errors
