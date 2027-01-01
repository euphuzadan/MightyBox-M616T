import {DATA_DIR} from './box.js'
import {STRONG_PERCENT, muxFrequency} from './weak-channels.js'

export const SCAN_RECORD_FILE = `${DATA_DIR}/channel-scan-install.json`

const ROUNDS = 3
const UNKNOWN_ID = 65535
const SAME_STRENGTH_POINTS = 10

export const copiesOf = (muxes) => muxes
  .filter((mux) => streamOf(mux) && muxes.some((other) => other !== mux &&
    streamOf(other) === streamOf(mux)))
  .map(muxFrequency)

export const streamOf = (mux) => hasServices(mux) && hasIds(mux) && `${mux.onid}:${mux.tsid}`

export const hasServices = (mux) => mux.num_svc > 0 && (mux.scan_result === 1 || mux.num_chn > 0)

export const bestCopy = (copies) => {
  const sound = copies.filter((copy) => !isMostlyBad(copy))
  const strong = sound.filter(isStrong)
  const candidates = [strong, sound, copies].find(({length}) => length)
  const strongest = Math.max(...candidates.map(strengthOf))
  return candidates
    .filter((copy) => strengthOf(copy) >= strongest - SAME_STRENGTH_POINTS)
    .sort((a, b) => errorsOf(a) - errorsOf(b) || b.services - a.services ||
      strengthOf(b) - strengthOf(a) || a.frequency - b.frequency)[0]
}

export const isPoorCopy = (copy) => isMostlyBad(copy) ||
  Boolean(copy.quality) && strengthOf(copy) < STRONG_PERCENT && !isClean(copy.quality)

export const measureCopies = async ({tunings, tuners, readAll}) => {
  const samples = new Map(tunings.map(({frequency}) => [frequency, []]))
  for (let round = 0; round < ROUNDS; round++) {
    for (let from = 0; from < tunings.length; from += tuners) {
      const replies = await readAll(tunings.slice(from, from + tuners)
        .map((tuning, at) => ({...tuning, tuner: (at + round) % tuners + 1})))
      for (const reply of replies) {
        const judged = isBad(reply)
          ? await readAlone({tuning: tuningOf(tunings, reply), readAll})
          : reply
        if (judged) samples.get(reply.frequency)?.push(judged)
      }
    }
  }
  return new Map([...samples].filter(([, replies]) => replies.length)
    .map(([frequency, replies]) => [frequency, qualityOf(replies)]))
}

export const scanRecord = ({at, plan, readings, decisions, tidy}) => ({
  at,
  by: 'installer',
  tidy,
  frequencies: [
    ...decisions,
    ...plan.filter(({frequency}) => decisions.every((made) => made.frequency !== frequency))
      .map(({frequency}) => ({frequency, result: 'no_signal'})),
  ].map((entry) => ({...entry, reading: readings.get(entry.frequency)})),
})

const readAlone = async ({tuning, readAll}) => (await readAll([{...tuning, tuner: 1}]))[0]

const tuningOf = (tunings, {frequency}) => tunings.find((tuning) => tuning.frequency === frequency)

const isBad = (reply) => !reply.locked || reply.errors !== 0

export const hasIds = ({onid, tsid}) => Boolean(onid || tsid) && tsid !== UNKNOWN_ID

const qualityOf = (replies) => {
  const locked = replies.filter((reply) => reply.locked)
  const strengths = locked.map(({strength}) => strength || 0)
  return {
    rounds: replies.length,
    badRounds: replies.filter(isBad).length,
    errors: locked.reduce((sum, {errors}) => sum + (errors || 0), 0),
    strength: locked.length
      ? Math.round(strengths.reduce((sum, strength) => sum + strength, 0) / locked.length)
      : 0,
  }
}

const isClean = ({rounds, badRounds}) => rounds >= ROUNDS && !badRounds

const isStrong = ({quality, isFaint}) => quality ? quality.strength >= STRONG_PERCENT : !isFaint

const isMostlyBad = ({quality, isWeak}) => quality
  ? quality.badRounds * 2 > quality.rounds
  : Boolean(isWeak)

const strengthOf = ({quality}) => quality?.strength ?? 0

const errorsOf = ({quality}) => quality?.badRounds ?? 0
