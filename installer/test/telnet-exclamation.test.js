import assert from 'node:assert/strict'
import {spawn} from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'
import test from 'node:test'
import {limited} from '../src/start-facts.js'
import {openShell} from '../src/telnet.js'

const FACT = 'printf "one\\ntwo\\n"'
const IN_TIME = {timeoutMs: 10000}

const serveShell = async (program) => {
  const shells = []
  const sockets = []
  const server = net.createServer((socket) => {
    let shell = null
    sockets.push(socket)
    socket.on('error', () => {})
    socket.write('box login: ')
    socket.on('data', (data) => {
      if (shell) return shell.stdin.write(data.toString().replaceAll('\r\n', '\n'))
      const [file, ...options] = program
      shell = spawn(file, options, {stdio: 'pipe', env: {...process.env, HISTFILE: '/dev/null'}})
      shells.push(shell)
      shell.stdin.on('error', () => {})
      shell.stdout.on('data', (text) => socket.write(text))
      shell.stderr.on('data', (text) => socket.write(text))
      socket.write('# ')
    })
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {port: server.address().port, close: () => {
    shells.forEach((shell) => shell.kill('SIGKILL'))
    sockets.forEach((socket) => socket.destroy())
    server.close()
  }}
}

const inBox = async (program, use) => {
  const server = await serveShell(program)
  try {
    const shell = await openShell({host: '127.0.0.1', port: server.port})
    await use(shell)
    shell.close()
  } finally {
    server.close()
  }
}

const readsAll = async (shell) => {
  const facts = await shell.run(limited({command: FACT, mark: 'M1'}), IN_TIME)
  assert.match(facts.output, /M1 one\s+M1 two/)
  const flushed = await shell.run('sync & flush=$!; wait $flush; echo "FLUSHED !now"',
    IN_TIME)
  assert.match(flushed.output, /FLUSHED !now/)
  assert.doesNotMatch(facts.output + flushed.output, /event not found|not found|llegal option/)
}

test('a command with an exclamation mark runs in the login shell of Service Mode', async () => {
  await inBox(['bash', '--norc', '--noprofile', '-i'], readsAll)
})

test('a login shell without history takes the same start', async () => {
  await inBox(['sh'], readsAll)
})

const HAS_DASH = fs.existsSync('/bin/dash')

test('a login shell that refuses the option goes on', {skip: !HAS_DASH}, async () => {
  await inBox(['/bin/dash'], readsAll)
})
