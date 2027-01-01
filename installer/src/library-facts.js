import {fingerprint} from './box.js'
import {checkLibrariesOnBox} from './compat-check.js'
import {LIBRARY_CHECK_FILE, runLibraryCheck} from './library-check.js'

export const withLibraryFacts = ({shell, ui, compat, work, limitMs = LIMIT_MS}) =>
  work().catch(async (error) => {
    const stop = [error, error.cause].find((reason) => reason?.code === 'memory-setting')
    if (!stop) throw error
    const read = () => readLibraryFacts({shell, compat, limitMs})
    const lines = await (ui?.step?.('Check the box libraries', read) ?? read())
    stop.boxDetails = [...(stop.boxDetails ?? []), ...lines]
    throw error
  })

export const readLibraryFacts = async ({shell, compat, limitMs = LIMIT_MS}) => {
  const late = lateAfter(limitMs)
  const box = stoppable({shell, late})
  const read = (title, work) => Promise.race([work(), late.promise])
    .catch((error) => [`${title}: could not be read (${error.message})`])
  try {
    return [
      ...await read('Library files', async () => fileLines((await fingerprint(box)).hashes)),
      ...await read('Library functions', () => functionLines({shell: box, required: compat?.required})),
      ...await read('Library check', async () =>
        checkLines(await runLibraryCheck({shell: box, program: compat?.libraryCheck}))),
    ]
  } finally {
    late.stop()
  }
}

const stoppable = ({shell, late}) => {
  const unlessLate = (work) => async (...args) => {
    if (late.isOver() && !String(args[0]).startsWith(`rm -f ${LIBRARY_CHECK_FILE}`)) throw new Error(TOO_LONG)
    return work(...args)
  }
  return {run: unlessLate((...args) => shell.run(...args)), upload: unlessLate((...args) => shell.upload(...args))}
}

const TOO_LONG = 'the check took too long'
const LIMIT_MS = 100000
const MAX_NAMED = 12

const fileLines = (hashes) => {
  const files = Object.entries(hashes)
  return files.length ? files.map(([file, sum]) => `Library file ${file}: checksum ${sum}`)
    : ['Library files: could not be read']
}

const functionLines = async ({shell, required}) => {
  if (!required) return ['Library functions: not checked (the installer has no list of them)']
  const {libraries, missing} = await checkLibrariesOnBox({shell, required})
  return [`Library functions: ${Object.keys(libraries).length} libraries checked, ${missing.length} missing`,
    ...named(missing.map(({library, symbol}) => symbol ? `${symbol} in ${library}` : `the library ${library}`))
      .map((name) => `Library functions, missing: ${name}`)]
}

const checkLines = ({ran, reason, mismatch, places, lines}) => {
  const all = Object.entries(places)
  const moved = all.filter(([, {state}]) => state !== 'confirmed')
  const sizes = lines.filter((line) => line.startsWith('FREETVBOXD MAKER_SIZE '))
  const wrongSizes = sizes.filter((line) => !/ FITS=1$/.test(line))
  return [
    `Library check: ${ran ? mismatch ? `differs at ${mismatch}` : 'passed' : `not finished (${reason})`}`,
    ...(all.length ? [`Library check, positions: ${all.length - moved.length} confirmed, ${moved.length} not`] : []),
    ...named(moved.map(([name, {state, at, usual}]) => `${name} is ${state}, at ${at}, usually ${usual}`))
      .map((text) => `Library check, position: ${text}`),
    ...(sizes.length ? [`Library check, sizes: ${sizes.length - wrongSizes.length} fit, ${wrongSizes.length} don't`] : []),
    ...named(wrongSizes.map((line) => line.replace('FREETVBOXD MAKER_SIZE ', '')))
      .map((text) => `Library check, size: ${text}`),
  ]
}

const named = (all) => all.length <= MAX_NAMED ? all
  : [...all.slice(0, MAX_NAMED), `${all.length - MAX_NAMED} more`]

const lateAfter = (ms) => {
  let timer
  let isOver = false
  const promise = new Promise((_resolve, reject) => {
    timer = setTimeout(() => {
      isOver = true
      reject(new Error(TOO_LONG))
    }, ms)
  })
  promise.catch(() => {})
  return {promise, isOver: () => isOver, stop: () => clearTimeout(timer)}
}
