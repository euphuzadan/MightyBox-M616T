import {DATA_DIR} from './box.js'
import {withoutBody} from './http-reply.js'

export const STRONG_PERCENT = 50
const BUSY_RETRIES = 15
const BUSY_ROUND_MS = 11000
const OFFSET_LIMIT = 6
const NEAR_HZ = 500000
const OFFSET_KHZ = {7: 125, 8: 167}
const TOO_QUICK_TO_SEARCH_MS = 1000

export const readSignal = async ({shell, address, frequency, bandwidth, fetchReply = fetch,
  pause = sleep}) => {
  const path = `/lock/${frequency}/${bandwidth}`
  const read = async () => await readWhenFree({pause, ask: () => askBox({shell, path})}) ??
    await readWhenFree({pause, ask: () => askOverNetwork({address, path, fetchReply})}) ?? NO_LOCK
  const first = await read()
  if (first === BUSY) return UNCHECKED
  if (!isWeakReading(first)) return {...factsOf(first), weak: false, ms: first.ms}
  const second = await read()
  if (second === BUSY) return UNCHECKED
  if (isClean(first) && isClean(second) && isWeakReading(second)) return readThird({read, second})
  return {...factsOf(second.locked ? second : first), locked: true,
    weak: !second.locked || isWeakReading(second)}
}

const readThird = async ({read, second}) => {
  const third = await read()
  if (third === BUSY) return UNCHECKED
  const judged = third.locked ? third : second
  return {...factsOf(judged), locked: true, weak: !isClean(third),
    faint: isClean(third) && isWeakReading(third)}
}

const isClean = ({locked, errors, sampled}) => Boolean(locked && sampled) && errors === 0

export const readTogether = async ({shell, tunings}) => {
  const {code, output} = await shell.run(`/sbin/chroot ${DATA_DIR}/alpine /bin/sh -c ` +
    `'${tunings.map(curlInBackground).join(' ')} wait'`, {timeoutMs: 60000})
    .catch(() => ({code: 1}))
  if (code !== 0) return []
  const asked = new Set(tunings.map(({frequency}) => frequency))
  return (output.match(/\{[^{}]*\}/g) || []).map(parseReply)
    .filter((reply) => reply && asked.has(reply.frequency))
    .map((reply) => ({frequency: reply.frequency, ...factsOf(reply), ms: reply.ms,
      halfLock: Boolean(reply.half_lock),
      weak: isWeakReading({...reply, sampled: true})}))
}

export const findSignals = async ({plan, read, readAll, tuners = 1, onProgress = () => {},
  pause = sleep}) => {
  const all = plan.map(lookAt)
  const foundCount = () => all.filter(({locked}) => locked).length
  const report = ({stage, tunings, checked, total}) => onProgress({stage,
    frequencies: tunings.map(({frequency}) => frequency), checked, total, found: foundCount()})
  const canReadAll = readAll && tuners > 1
  if (canReadAll) {
    const answering = await lookTogether({stage: 'first', rounds: roundsOf({looks: all, tuners}),
      readAll, report, pause})
    const missing = all.filter(({locked}) => !locked)
    if (answering) await lookTogether({stage: 'again',
      rounds: roundsOnOtherTuners({looks: missing, tuners}), readAll, report, pause})
  }
  const nothing = all.filter(({locked}) => !locked)
  const beside = nothing.filter(({halfLock}) => halfLock).slice(0, OFFSET_LIMIT)
    .flatMap(({tuning}) => looksBeside(tuning))
  if (canReadAll && beside.length) await lookTogether({stage: 'beside',
    rounds: roundsOf({looks: beside, tuners}), readAll, report, pause})
  all.push(...beside.filter(({locked, answers}) => locked || !answers))
  const unclear = all.filter(({answers, locked, weak}) => locked ? weak : answers < 2)
  const unchecked = await lookAlone({looks: unclear, read, report,
    stage: canReadAll ? 'alone' : 'first'})
  const found = all.filter(({locked}) => locked)
  return {tunings: found.map(({tuning}) => tuning),
    frequencies: found.map(({tuning}) => tuning.frequency),
    weakFrequencies: found.filter(({weak}) => weak).map(({tuning}) => tuning.frequency),
    faintFrequencies: found.filter(({faint}) => faint).map(({tuning}) => tuning.frequency),
    unchecked: unchecked.map(({tuning}) => tuning),
    tunersFailed: all.length > 0 && !found.length &&
      all.every(({longestMs}) => longestMs < TOO_QUICK_TO_SEARCH_MS)}
}

const lookAt = (tuning) => ({tuning, answers: 0, locked: false, weak: false, longestMs: 0})

const looksBeside = ({frequency, bandwidth}) => [1, -1].map((side) => lookAt({
  frequency: frequency + side * OFFSET_KHZ[bandwidth] * 1000, bandwidth}))

const longestOf = ({longestMs}, {ms = Infinity}) => Math.max(longestMs, ms)

const lookTogether = async ({stage, rounds, readAll, report, pause}) => {
  const total = rounds.flat().length
  let checked = 0
  for (const round of rounds) {
    const tunings = round.map(({look, tuner}) => ({...look.tuning, tuner}))
    report({stage, tunings, checked, total})
    const replies = await readTwiceIfBusy({tunings, readAll, pause})
    if (!replies.length) return false
    for (const {look} of round) {
      const reply = replies.find(({frequency}) => frequency === look.tuning.frequency)
      if (reply) Object.assign(look, {answers: look.answers + 1, locked: reply.locked,
        weak: reply.weak, halfLock: look.halfLock || reply.halfLock,
        longestMs: longestOf(look, reply)})
    }
    checked += round.length
    report({stage, tunings, checked, total})
  }
  return true
}

const readTwiceIfBusy = async ({tunings, readAll, pause}) => {
  const replies = await readAll(tunings)
  if (replies.length) return replies
  await pause(BUSY_ROUND_MS)
  return readAll(tunings)
}

const lookAlone = async ({looks, read, report, stage}) => {
  const check = async (waiting) => {
    const busy = []
    for (const [checked, look] of waiting.entries()) {
      const progress = {stage, tunings: [look.tuning], total: waiting.length}
      report({...progress, checked})
      const signal = await read(look.tuning)
      if (signal.busy) busy.push(look)
      else Object.assign(look, {longestMs: longestOf(look, signal)},
        signal.locked && {locked: true, weak: signal.weak, faint: Boolean(signal.faint)})
      report({...progress, checked: checked + 1})
    }
    return busy
  }
  return check(await check(looks))
}

const roundsOf = ({looks, tuners}) => looks.reduce((rounds, look, at) => {
  const tuner = at % tuners + 1
  look.tuner = tuner
  if (tuner === 1) rounds.push([])
  rounds.at(-1).push({look, tuner})
  return rounds
}, [])

const roundsOnOtherTuners = ({looks, tuners}) => {
  const queues = Array.from({length: tuners}, (_, at) =>
    looks.filter(({tuner}) => tuner === at + 1).map((look) => ({look, tuner: (at + 1) % tuners + 1})))
  const longest = Math.max(...queues.map(({length}) => length))
  return Array.from({length: longest}, (_, at) => queues.flatMap((queue) => queue[at] || []))
}

const curlInBackground = ({frequency, bandwidth, tuner}) => '/usr/bin/curl -s --max-time 45 ' +
  `"http://127.0.0.1:9990/lock/${frequency}/${bandwidth}?tuner=${tuner}" &`

const factsOf = ({locked, strength, errors}) => ({locked, strength, errors})

export const isWeakReading = ({locked, strength, errors, sampled}) => {
  if (!locked || strength === undefined) return false
  return strength < STRONG_PERCENT || Boolean(sampled && (errors === undefined || errors > 0))
}

export const weakGroupOf = ({mux, services}) => {
  const named = services
    .filter((service) => service.multiplex_uuid === mux.uuid && service.svcname &&
      service.enabled !== false && !service.encrypted)
    .sort((a, b) => isRadio(a) - isRadio(b) || (a.lcn || a.sid) - (b.lcn || b.sid))
  return {frequency: muxFrequency(mux), name: named[0]?.svcname, channels: named.length}
}

export const isNear = (one, other) => Math.abs(one - other) < NEAR_HZ

export const muxFrequency = (mux) => Number(/\/mux\/(\d+)/.exec(mux.iptv_url || '')?.[1]) || null

export const weakChannelsNotice = (groups = []) => {
  if (!groups.length) return ''
  return `${skippedSentence(groups)} After you fix the aerial, choose Settings › Channels › ` +
    'Add channels › Scan for channels on the TV.'
}

export const faintChannelsNotice = (groups = []) => {
  if (!groups.length) return ''
  const has = groups.length === 1 && groups[0].name ? 'has' : 'have'
  return (`${joinWords(groups.map(groupLabel))} ${has} a weak signal, so the picture may ` +
    'break up.')
    .replace(/^the/, 'The')
}

const skippedSentence = (groups) => {
  const labels = joinWords(groups.map(groupLabel))
  const [only] = groups
  if (groups.length === 1 && only.name) {
    const skipped = only.channels === 1 ? 'it was' : `its ${only.channels} channels were`
    return `${labels} has a weak signal, so ${skipped} skipped.`
  }
  const total = groups.reduce((sum, {channels}) => sum + channels, 0)
  const skipped = groups.every(({name}) => name) ? `their ${total} channels were` : 'they were'
  return `${labels} have a weak signal, so ${skipped} skipped.`
    .replace(/^the/, 'The')
}

const groupLabel = ({name, frequency}) => name || `the channels on ${megahertz(frequency)} MHz`

const megahertz = (frequency) => (frequency / 1e6).toFixed(3).replace(/(\.\d)0+$/, '$1')

const joinWords = (words) => words.length < 2
  ? words.join('')
  : `${words.slice(0, -1).join(', ')} and ${words.at(-1)}`

const isRadio = ({dvb_servicetype: kind}) => Number(kind === 2 || kind === 10)

const readWhenFree = async ({ask, pause}) => {
  for (let attempt = 0; attempt < BUSY_RETRIES; attempt++) {
    const reply = await ask()
    if (reply !== BUSY) return reply
    await pause(1000)
  }
  return BUSY
}

const askBox = async ({shell, path}) => {
  const {code, output} = await shell.run(`/sbin/chroot ${DATA_DIR}/alpine /usr/bin/curl -s ` +
    `--max-time 40 http://127.0.0.1:9990${path}`, {timeoutMs: 60000}).catch(() => ({code: 1}))
  if (code !== 0) return null
  const reply = parseReply(output)
  return reply ? {...reply, sampled: true} : BUSY
}

const askOverNetwork = async ({address, path, fetchReply}) => {
  const response = await fetchReply(`http://${address}:9990${path}`,
    {signal: AbortSignal.timeout(60000)}).catch(() => null)
  if (response?.status === 503) {
    await withoutBody(response)
    return BUSY
  }
  const reply = parseReply(await response?.text().catch(() => ''))
  return reply && {...reply, sampled: false}
}

const parseReply = (text) => {
  try {
    const reply = JSON.parse(text)
    return typeof reply?.locked === 'boolean' ? reply : null
  } catch {
    return null
  }
}

const BUSY = 'busy'

const NO_LOCK = {locked: false}

const UNCHECKED = {locked: false, weak: false, busy: true}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
