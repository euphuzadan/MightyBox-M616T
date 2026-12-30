import {readFileSync} from 'node:fs'
import {fileURLToPath} from 'node:url'

export const readStarts = log => {
  const starts = []
  let key = null
  for (const line of log.split('\n')) {
    const at = Number(line.match(/ AT_MS=(\d+)/)?.[1] ?? NaN)
    if (line.includes('FREETVBOXD KEY ')) key = at
    if (line.includes('STAGE=ASKED ')) starts.push(startOf({line, at, key}))
    const start = starts.at(-1)
    if (start) addLine({start, line, at})
  }
  return starts
}

export const describeStart = start => {
  const from = start.key ?? start.stages[0].at
  const stages = start.stages.map(({name, at}) => `${name} ${at - from} ms`)
  return [`${start.game}: from the ${start.key === null ? 'request' : 'key'}: ${stages.join(', ')}`,
    ...start.notes].join('\n  ')
}

const main = () => {
  const path = process.argv[2]
  if (!path) {
    console.error('Use: node tools/health/game-start-times.mjs <copy of freetvboxd.log>')
    process.exit(2)
  }
  const starts = readStarts(readFileSync(path, 'utf8'))
  console.log(starts.map(describeStart).join('\n') || 'No game start in this log')
}

const KEY_LIMIT_MS = 1000

const startOf = ({line, at, key}) => ({
  game: line.match(/GAME=(\S+)/)[1],
  key: key !== null && at - key <= KEY_LIMIT_MS ? key : null,
  stages: [],
  notes: []
})

const addLine = ({start, line, at}) => {
  const stage = line.match(/GAME START STAGE=(\S+)/)?.[1]
  if (stage) start.stages.push({name: stage, at})
  const art = line.match(/GAME ART PART=(\S+) GAME=\S+ MS=(\d+)/)
  if (art) start.notes.push(`art ${art[1]}: ${art[2]} ms`)
  const load = line.match(/GAMES RUNNER BOARD .*LOAD_US=(\d+)/)
  if (load) start.notes.push(`game program load: ${Math.round(load[1] / 1000)} ms`)
  if (/OUTPUT GAME RATE FROM/.test(line)) start.notes.push(line.replace(/^.*OUTPUT /, 'output: '))
  const frames = line.match(/UI FRAME TIMES SCENE=cover-entrance (.*)/)
  if (frames) start.notes.push(`entrance frames: ${frames[1]}`)
}

if (process.argv[1] === fileURLToPath(import.meta.url)) main()
