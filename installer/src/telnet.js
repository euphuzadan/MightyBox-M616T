import net from 'node:net'
import crypto from 'node:crypto'
import {boxNameIn} from './box-login.js'

export const openShell = async ({host, port = 23, password, passwordFor, timeoutMs = 15000,
  isSameBox = () => true}) => {
  const session = await connect({host, port, timeoutMs})
  try {
    const {prompt, secret} = await logIn({session, password, passwordFor, timeoutMs, isSameBox})
    await session.prepare()
    session.openAnother = () => openShell({host, port, password: secret, timeoutMs,
      isSameBox: (next) => boxNameIn(next) === boxNameIn(prompt)})
    session.openStream = (program) => openStream({session, program, open: session.openAnother})
  } catch (error) {
    session.close()
    throw error
  }
  return session
}

export class TelnetError extends Error {
  constructor(message, code, prompt = null) {
    super(message)
    this.name = 'TelnetError'
    this.code = code
    this.prompt = prompt
  }
}

const IAC = 255
const NEGOTIATION = new Set([251, 252, 253, 254])
const REFUSAL = {253: 252, 251: 254}
const CHUNK_BYTES = 768

const connect = ({host, port, timeoutMs}) => new Promise((resolve, reject) => {
  const socket = net.createConnection({host, port})
  const failConnect = (error) => reject(new TelnetError(
    `Could not open telnet to ${host}:${port} (${error.code || error.message}).`, 'connect'))
  socket.setTimeout(timeoutMs, () => socket.destroy(Object.assign(new Error('timeout'), {
    code: 'ETIMEDOUT'})))
  socket.once('error', failConnect)
  socket.once('connect', () => {
    socket.off('error', failConnect)
    socket.setTimeout(0)
    resolve(createSession({socket, host}))
  })
})

const openStream = async ({session, program, open}) => {
  const second = await open()
  session.closeWith(second)
  return second.becomeStream(program)
}

const createSession = ({socket, host}) => {
  let buffer = ''
  let listener = null
  const followers = new Set()
  const closing = []
  let closed = false
  let waiter = null
  const wake = () => {
    if (!waiter) return
    const match = waiter.test(buffer)
    if (match === null) return
    const current = waiter
    waiter = null
    clearTimeout(current.timer)
    current.resolve(match)
  }
  socket.on('data', (data) => {
    if (listener) return listener(stripNegotiation({data, socket}))
    buffer += stripNegotiation({data, socket}).toString('latin1')
    wake()
  })
  socket.on('close', () => {
    closed = true
    closing.forEach((action) => action())
    followers.forEach((follower) => follower.cut())
    clearTimeout(waiter?.timer)
    waiter?.reject(new TelnetError(`The box at ${host} closed the telnet session.`, 'closed'))
  })
  socket.on('error', () => {})
  const waitFor = ({test, timeoutMs, what}) => new Promise((resolve, reject) => {
    if (closed) return reject(new TelnetError(`The box at ${host} closed the telnet session.`,
      'closed'))
    const timer = setTimeout(() => {
      waiter = null
      reject(new TelnetError(`Timed out after ${timeoutMs / 1000} s waiting for ${what}.`, 'timeout'))
    }, timeoutMs)
    waiter = {test, resolve, reject, timer}
    wake()
  })
  const write = (text) => socket.write(Buffer.from(text, 'latin1'))
  const takeUntil = (marker) => {
    const at = buffer.indexOf(marker)
    const taken = buffer.slice(0, at)
    buffer = buffer.slice(at + marker.length)
    return taken
  }
  const session = {
    host,
    waitFor,
    write,
    takeUntil,
    peek: () => buffer,
    clear: () => { buffer = '' },
    close: () => {
      followers.forEach((follower) => follower.cut())
      socket.end()
    },
    cut: () => {
      followers.forEach((follower) => follower.cut())
      socket.destroy()
    },
    closeWith: (follower) => {
      if (closed) follower.cut()
      followers.add(follower)
      follower.onClose(() => followers.delete(follower))
    },
    onClose: (action) => closed ? action() : closing.push(action),
    becomeStream: (program) => {
      write(`exec ${program}\r\n`)
      return {
        onData: (next) => {
          listener = next
          if (buffer) next(Buffer.from(buffer, 'latin1'))
          buffer = ''
        },
        onClose: session.onClose,
        write: (data) => writeAll({socket, data, host}),
        end: () => socket.end(),
        cut: () => socket.destroy(),
      }
    },
    prepare: async () => {
      write('stty -echo 2>/dev/null; PS1=""; PS2=""; export PS1 PS2\r\n')
      write('(set +H) 2>/dev/null && set +H\r\n')
      await run({session, command: 'true', timeoutMs: 10000})
    },
    run: (command, options = {}) => run({session, command, ...options}),
    upload: (options) => upload({session, ...options}),
  }
  return session
}

const logIn = async ({session, password, passwordFor, timeoutMs, isSameBox}) => {
  await session.waitFor({test: (text) => /login: *$/m.test(text) || null, timeoutMs,
    what: 'the login prompt'})
  const prompt = session.peek()
  if (!isSameBox(prompt)) {
    throw new TelnetError('The second login reached another box.', 'auth')
  }
  session.clear()
  session.write('root\r\n')
  const reply = await session.waitFor({
    test: (text) => (/assword: *$/m.test(text) && 'password') || (/[#$] *$/m.test(text) && 'shell')
      || null,
    timeoutMs, what: 'a password prompt or shell'})
  if (reply === 'shell') {
    session.clear()
    return {prompt, secret: null}
  }
  const secret = password || await passwordFor?.(prompt)
  if (!secret) {
    throw new TelnetError('The box needs a telnet password, and the installer does not have one.',
      'auth', prompt)
  }
  session.clear()
  session.write(`${secret}\r\n`)
  const outcome = await session.waitFor({
    test: (text) => (/incorrect/i.test(text) && 'denied') || (/[#$] *$/m.test(text) && 'shell')
      || null,
    timeoutMs, what: 'the shell after the password'})
  if (outcome === 'denied') throw new TelnetError('The telnet password is wrong.', 'auth', prompt)
  session.clear()
  return {prompt, secret}
}

const run = async ({session, command, timeoutMs = 60000}) => {
  const marker = `__FM_${crypto.randomBytes(6).toString('hex')}__`
  session.write(`${command}\r\necho "${marker}$?${marker}"\r\n`)
  const pattern = new RegExp(`${marker}(\\d+)${marker}`)
  const code = await session.waitFor({
    test: (text) => text.match(pattern)?.[1] ?? null, timeoutMs,
    what: `"${command.slice(0, 60)}" to finish`})
  const output = session.takeUntil(`${marker}${code}${marker}`)
  return {code: Number(code), output: cleanOutput(output)}
}

const upload = async ({session, data, path, mode = '644', onBytes}) => {
  const temporary = `${path}.part`
  await session.run(`rm -f '${temporary}'; : > '${temporary}'`)
  for (let at = 0; at < data.length; at += CHUNK_BYTES) {
    const chunk = data.subarray(at, at + CHUNK_BYTES)
    const {code} = await session.run(`printf '${octalOf(chunk)}' >> '${temporary}'`)
    if (code !== 0) throw new TelnetError(`Writing ${path} failed at byte ${at}.`, 'upload')
    onBytes?.(at + chunk.length)
  }
  const expected = crypto.createHash('md5').update(data).digest('hex')
  const {output} = await session.run(`md5sum '${temporary}'`)
  if (!output.startsWith(expected)) {
    await session.run(`rm -f '${temporary}'`)
    throw new TelnetError(`${path} arrived damaged (checksum mismatch).`, 'checksum')
  }
  const moved = await session.run(`chmod ${mode} '${temporary}' && mv '${temporary}' '${path}'`)
  if (moved.code !== 0) throw new TelnetError(`Could not move ${path} into place.`, 'upload')
  return expected
}

const writeAll = ({socket, data, host}) => new Promise((resolve, reject) => {
  const closed = () => new TelnetError(`The box at ${host} closed the telnet session.`, 'closed')
  if (socket.destroyed) return reject(closed())
  socket.write(data, (error) => error ? reject(closed()) : resolve())
})

const stripNegotiation = ({data, socket}) => {
  const kept = []
  for (let i = 0; i < data.length; i++) {
    if (data[i] !== IAC || i + 1 >= data.length) {
      kept.push(data[i])
      continue
    }
    const verb = data[i + 1]
    if (NEGOTIATION.has(verb) && i + 2 < data.length) {
      if (REFUSAL[verb]) socket.write(Buffer.from([IAC, REFUSAL[verb], data[i + 2]]))
      i += 2
      continue
    }
    if (verb === IAC) kept.push(IAC)
    i += 1
  }
  return Buffer.from(kept)
}

const octalOf = (bytes) => [...bytes].map((byte) => `\\${byte.toString(8).padStart(3, '0')}`).join('')

const cleanOutput = (text) => text.replace(/\r/g, '').replace(/^\n+/, '').replace(/\n+$/, '')
