import net from 'node:net'
import {DATA_DIR} from './box.js'
import {COMMAND_HANGS, SSH_PORT, saveSshPort} from './ssh.js'

export const SSH_STOPPED = 'ssh-stopped'
export const SECOND_PORT = 9922
export const STAGES = {connection: 'no-connection', banner: 'no-banner', login: 'no-login',
  key: 'key-refused', command: 'commands-fail', hang: 'commands-hang'}

export const connectOverSsh = async ({shell, renewKey, onRepair = () => {}, secondPort = SECOND_PORT,
  savePort = saveSshPort, readStage = stageOf, port = SSH_PORT, onSecondPort = () => {}, ...access}) => {
  const first = await trySsh(access)
  if (!first) return
  const {host, keyFile} = access
  const lines = [`First try: ${await stageWords({error: first, host, port, readStage})}`,
    ...await readSshState(shell)]
  onRepair()
  lines.push(...await repairSsh({shell, renewKey}))
  const last = await trySsh({...access, tries: AFTER_REPAIR_TRIES})
  if (!last) return
  const stage = await readStage({error: last, host, port})
  const state = await readSshState(shell)
  lines.push(`Try after the repair: ${stage}: ${errorWords(last)}`, ...state)
  if (canUseSecondPort({stage, state})) {
    const second = await trySecondPort({shell, access, secondPort})
    lines.push(...second.lines)
    if (second.isOpen) {
      await savePort({keyFile, port: secondPort})
      return onSecondPort(lines)
    }
  }
  throw sshStopped({error: last, stage, state, lines})
}

export const trySsh = async ({host, keyFile, openSsh, port, tries = FIRST_TRIES, pauseMs = 3000}) => {
  let before = null
  for (let attempt = 1; ; attempt++) {
    const error = await openSsh({host, keyFile, ...(port && {port})})
      .then((ssh) => ssh.close(), (reason) => reason)
    if (!error) return null
    const refusal = refusalOf(error)
    const isClear = Boolean(refusal) && refusal === before
    if (isClear || attempt >= tries) return error
    before = refusal
    await sleep(pauseMs)
  }
}

export const refusalOf = (error) => {
  if (error.code === 'host-key') return 'host-key'
  if (error.exitCode !== undefined) return STAGES.command
  if (error.cause?.code === COMMAND_HANGS) return STAGES.hang
  if (error.cause?.code === 'ECONNREFUSED') return 'refused'
  return REFUSED_LEVELS[error.cause?.level] ?? null
}

export const stageOf = async ({error, host, port = SSH_PORT, timeoutMs = BANNER_MS}) => {
  const refusal = refusalOf(error)
  if ([STAGES.command, STAGES.hang, STAGES.key].includes(refusal)) return refusal
  if (refusal === 'refused') return STAGES.connection
  if (['host-key', 'handshake'].includes(refusal)) return STAGES.login
  return readBannerStage({host, port, timeoutMs})
}

export const readSshState = (shell) => runScript({shell, action: 'ssh-state'})

export const causeOf = ({stage, state}) => {
  const listeners = state.map((line) => /^LISTENS (\S+)/.exec(line)?.[1]).filter(Boolean)
  if (listeners.includes('box')) return 'port-taken'
  if ([STAGES.command, STAGES.hang, STAGES.key].includes(stage)) return stage
  if (!listeners.length) return state.some(isRead) ? 'not-running' : 'unknown'
  if (state.includes('HOST_SHELL fails')) return STAGES.command
  if (stage !== STAGES.connection) return stage
  return answersOnBox(state) ? 'blocked' : 'unknown'
}

const FIRST_TRIES = 3
const AFTER_REPAIR_TRIES = 2
const BANNER_MS = 8000
const REFUSED_LEVELS = {'client-authentication': STAGES.key, handshake: 'handshake'}
const STATE_WORDS = /^(LISTENS|PROCESS|FILE|BANNER|HOST_SHELL|KEYS|LOG|SSH|Not read:)( |$)/
const START_SCRIPT = `${DATA_DIR}/start-alpine.sh`
const SCRIPT_MS = 90000

const readBannerStage = ({host, port, timeoutMs}) => new Promise((resolve) => {
  const socket = net.createConnection({host, port})
  let reached = STAGES.connection
  const finish = (stage) => {
    clearTimeout(timer)
    socket.destroy()
    resolve(stage)
  }
  const timer = setTimeout(() => finish(reached), timeoutMs)
  socket.on('connect', () => { reached = STAGES.banner })
  socket.on('data', (data) => finish(/^SSH-/.test(data.toString('latin1')) ? STAGES.login : STAGES.banner))
  socket.on('error', () => finish(reached))
  socket.on('close', () => finish(reached))
})

const canUseSecondPort = ({stage, state}) => causeOf({stage, state}) === 'blocked' ||
  (stage === STAGES.banner && causeOf({stage, state}) === stage && answersOnBox(state))

const trySecondPort = async ({shell, access, secondPort}) => {
  const opened = await runScript({shell, action: 'ssh-open-second-port'})
  const error = opened.includes('SSH second port ready')
    ? await trySsh({...access, port: secondPort, tries: AFTER_REPAIR_TRIES})
    : new Error('it did not start on the box')
  if (!error) return {isOpen: true, lines: [...opened, `Port ${secondPort} works, so port 22 is blocked on the way.`]}
  const closed = await runScript({shell, action: 'ssh-close-second-port'})
  return {isOpen: false, lines: [...opened, `Try on port ${secondPort}: ${errorWords(error)}`, ...closed]}
}

const answersOnBox = (state) => state.some((line) => /^BANNER SSH-/.test(line))

const stageWords = async ({error, host, port, readStage}) =>
  `${await readStage({error, host, port})}: ${errorWords(error)}`

const repairSsh = async ({shell, renewKey}) => {
  const failure = await renewKey().then(() => null, (error) => error)
  const lines = await runScript({shell, action: 'ssh-repair'})
  return [...(failure ? [`SSH key not written: ${failure.message}`] : []), ...lines]
}

const runScript = async ({shell, action}) => {
  const {output} = await shell.run(`sh ${START_SCRIPT} ${action} 2>&1`, {timeoutMs: SCRIPT_MS})
    .catch((error) => ({output: `Not read: ${error.message}`}))
  return output.split('\n').map((line) => line.trim()).filter((line) => STATE_WORDS.test(line))
}

const isRead = (line) => /^(BANNER|HOST_SHELL|KEYS)( |$)/.test(line)

const sshStopped = ({error, stage, state, lines}) => Object.assign(
  new Error(`SSH did not connect: ${stage}: ${errorWords(error)}`, {cause: error}),
  {code: SSH_STOPPED, sshCause: causeOf({stage, state}), sshLines: lines})

const errorWords = (error) => {
  const {cause, exitCode, output} = error
  if (exitCode !== undefined) return `the command ended with ${exitCode} (${firstLine(output)})`
  if (!cause) return error.message
  return [cause.message, cause.level, cause.code].filter(Boolean).join(', ')
}

const firstLine = (output) => String(output ?? '').split('\n')[0].slice(0, 120) || 'no output'

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
