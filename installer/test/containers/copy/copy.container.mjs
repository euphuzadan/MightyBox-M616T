import '../only-in-container.mjs'
import {test, before, after} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'
import net from 'node:net'
import path from 'node:path'
import {spawn, execFileSync} from 'node:child_process'
import {openShell} from '../../../src/telnet.js'
import {openSshShell} from '../../../src/ssh.js'
import {ensureSshKey} from '../../../src/ssh-key.js'
import {copyFiles, endReceiverCommand, escapeBytes} from '../../../src/fast-copy.js'
import {newHostKey, startSshServer, temporaryFolder} from '../../ssh-server-fixture.js'

const BUSYBOX = '/box/busybox'
const PORT = 2323
const RECEIVER = '/v/installer/receiver/receive-files'
const MB = 1024 * 1024
const receiver = fs.readFileSync(RECEIVER)
let telnetd

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
const newFolder = () => fs.mkdtempSync('/var/tmp/copy-')
const running = () => execFileSync('/host-tools/busybox', ['ps', '-o', 'pid,args'], {encoding: 'utf8'}).split('\n')
  .filter((line) => / [^ ]*(qemu[^ ]* )?[^ ]*\/copy-receiver/.test(line) && !line.includes('node '))
const allGone = async (seconds = 3) => {
  for (let at = 0; at < seconds * 20 && running().length; at++) await sleep(50)
  assert.deepEqual(running(), [])
}
const leftIn = (folder) => fs.readdirSync(folder).sort()

const startProxy = async (onData) => {
  const links = []
  const server = net.createServer((near) => {
    const link = {near, far: net.connect(PORT, '127.0.0.1'), sent: 0, index: links.length}
    links.push(link)
    link.cut = () => {
      near.destroy()
      link.far.destroy()
    }
    near.on('data', (data) => {
      link.sent += data.length
      onData({link, data, pass: (bytes = data) => link.far.write(bytes)})
    })
    link.far.on('data', (data) => near.write(data))
    for (const [one, other] of [[near, link.far], [link.far, near]]) {
      one.on('error', () => {})
      one.on('close', () => link.isStuck || other.destroy())
    }
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {port: server.address().port, links, close: () => server.close()}
}

const filesIn = (folder, ...sizes) => sizes.map((size, index) => ({path: `${folder}/file-${index}`,
  data: crypto.randomBytes(size), mode: index % 2 ? '644' : '755'}))

const isThere = (files) => files.forEach(({path: file, data, mode}) => {
  assert.ok(fs.readFileSync(file).equals(data), file)
  assert.equal((fs.statSync(file).mode & 0o777).toString(8), mode)
  assert.equal(fs.statSync(file).uid, 0)
})

const copy = async ({files, folder, port = PORT, ...options}) => {
  const shell = await openShell({host: '127.0.0.1', port})
  const uploads = []
  const counted = {...shell, upload: (file) => (uploads.push(file.path), shell.upload(file))}
  const events = []
  const started = Date.now()
  try {
    await copyFiles({shell: counted, receiver, files, path: `${folder}/copy-receiver`,
      ui: {progress: (event) => events.push(event)}, ...options})
  } finally {
    shell.close()
  }
  return {seconds: (Date.now() - started) / 1000, uploads, events}
}

before(async () => {
  fs.writeFileSync('/login.sh', "#!/bin/sh\nprintf 'M616T login: '\nread -r name\nPS1='# ' exec /bin/sh -i\n",
    {mode: 0o755})
  telnetd = spawn(BUSYBOX, ['telnetd', '-F', '-p', String(PORT), '-l', '/login.sh'], {stdio: 'inherit'})
  await sleep(500)
})

after(() => telnetd.kill())

test('25 MB arrive whole with the right modes, and nothing stays', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 8 * MB, 0, 1, 4 * MB, 700, 13 * MB)
  const {seconds, uploads, events} = await copy({files, folder})
  isThere(files)
  assert.deepEqual(uploads, [`${folder}/copy-receiver`])
  assert.deepEqual(leftIn(folder), files.map(({path: file}) => path.basename(file)))
  assert.ok(events.length <= seconds * 10 + 2)
  assert.equal(events.at(-1).bytes, events.at(-1).total)
  await allGone()
  console.log(`25 MB in ${seconds} s, ${events.length} events`)
})

test('the bytes that telnet changes arrive as they are', async () => {
  const folder = newFolder()
  const hard = [0xff, 0x0d, 0x0a, 0x00, 0x7d, 0x03, 0x04, 0x11, 0x13, 0x1a, 0xff, 0xff, 0x0d, 0x00, 0xf4]
  const files = [{path: `${folder}/hard`, mode: '644',
    data: Buffer.from(Array.from({length: 3 * MB}, (_, at) => hard[(at * 7 + (at >> 5)) % hard.length]))},
  {path: `${folder}/commands`, mode: '755', data: Buffer.alloc(2 * MB, 0xff)}]
  const {uploads} = await copy({files, folder})
  isThere(files)
  assert.equal(uploads.length, 1)
})

test('a connection that breaks in the middle goes on after the last good file', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 2 * MB, 2 * MB, 2 * MB)
  const proxy = await startProxy(({link, pass}) => {
    if (link.index !== 1 || link.sent < 3 * MB) return pass()
    link.near.pause()
    setTimeout(link.cut, 500)
  })
  const {uploads} = await copy({files, folder, port: proxy.port})
  isThere(files)
  assert.equal(uploads.length, 2)
  assert.equal(proxy.links.length, 3)
  assert.ok(proxy.links[2].sent < 5 * MB)
  await allGone()
  assert.equal(leftIn(folder).length, 3)
  proxy.close()
})

test('a network that goes silent ends the old receiver before the next one starts', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 2 * MB, 2 * MB)
  const proxy = await startProxy(({link, pass}) => {
    link.isStuck = link.index === 1 && link.sent > 3 * MB
    if (!link.isStuck) pass()
  })
  const {uploads} = await copy({files, folder, port: proxy.port, timing: {silentMs: 1500}})
  isThere(files)
  assert.equal(uploads.length, 2)
  await allGone()
  assert.deepEqual(leftIn(folder), ['file-0', 'file-1'])
  proxy.links.forEach(({cut}) => cut())
  proxy.close()
})

test('changed bytes never go into place, and the slow way brings the file', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 100000, 90000)
  fs.writeFileSync(files[1].path, 'the file before')
  let changed = false
  const proxy = await startProxy(({link, data, pass}) => {
    if (link.index === 1 && link.sent > 150000 && !changed) {
      changed = true
      assert.equal(fs.readFileSync(files[1].path, 'utf8'), 'the file before')
      const at = data.findIndex((byte, place) => place > 1000 && byte > 0x20 && byte < 0x70)
      data[at] ^= 1
    }
    pass(data)
  })
  const {uploads} = await copy({files, folder, port: proxy.port})
  isThere(files)
  assert.deepEqual(uploads, [`${folder}/copy-receiver`, files[1].path])
  await allGone()
  proxy.close()
})

test('a full drive stops the copy, keeps the old file and leaves no part', async () => {
  const folder = '/small'
  const files = filesIn(folder, 100000, 3 * MB)
  fs.writeFileSync(files[1].path, 'the file before')
  await assert.rejects(copy({files, folder}), {code: 'full'})
  assert.equal(fs.readFileSync(files[1].path, 'utf8'), 'the file before')
  await allGone()
  assert.deepEqual(leftIn(folder), ['file-0', 'file-1'])
})

test('a slow link brings everything the fast way', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 300000)
  const queue = {at: Promise.resolve()}
  const proxy = await startProxy(({link, data, pass}) => {
    if (link.index !== 1) return pass()
    for (let at = 0; at < data.length; at += 5000) {
      const part = data.subarray(at, at + 5000)
      queue.at = queue.at.then(() => sleep(50)).then(() => pass(part))
    }
  })
  const {uploads, seconds} = await copy({files, folder, port: proxy.port, timing: {silentMs: 1500}})
  isThere(files)
  assert.equal(uploads.length, 1)
  assert.ok(seconds > 2)
  proxy.close()
})

test('a person who stops the copy leaves no program and no part', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 20 * MB, 20 * MB)
  const shell = await openShell({host: '127.0.0.1', port: PORT})
  const copying = copyFiles({shell, receiver, files, path: `${folder}/copy-receiver`,
    ui: {progress: ({bytes}) => bytes > MB && shell.close()}})
  await assert.rejects(copying)
  await allGone()
  assert.deepEqual(leftIn(folder).filter((name) => name.endsWith('.part')), [])
})

test('an installer that is killed leaves no program and no part', async () => {
  const folder = newFolder()
  const program = `import {openShell} from '/v/installer/src/telnet.js'
    import {copyFiles} from '/v/installer/src/fast-copy.js'
    import fs from 'node:fs'
    const shell = await openShell({host: '127.0.0.1', port: ${PORT}})
    await copyFiles({shell, receiver: fs.readFileSync('${RECEIVER}'), path: '${folder}/copy-receiver',
      files: [{path: '${folder}/big', data: Buffer.alloc(200000000, 7)}],
      ui: {progress: ({bytes}) => console.log(bytes)}})`
  const child = spawn(process.execPath, ['--input-type=module', '-e', program])
  await new Promise((resolve) => child.stdout.once('data', resolve))
  assert.equal(running().length, 1)
  child.kill('SIGKILL')
  await allGone()
  assert.deepEqual(leftIn(folder), [])
})

const direct = ({folder, name = 'copy-receiver'}) => {
  fs.copyFileSync(RECEIVER, `${folder}/${name}`)
  fs.chmodSync(`${folder}/${name}`, 0o755)
  const child = spawn(`${folder}/${name}`)
  const said = []
  child.stdout.on('data', (data) => said.push(data.toString()))
  child.stdin.on('error', () => {})
  const ended = new Promise((resolve) => child.on('close', () => resolve(said.join(''))))
  return {child, ended}
}

test('a receiver with no input for 20 seconds ends, deletes the part and is deleted itself', async () => {
  const folder = newFolder()
  const {child, ended} = direct({folder})
  child.stdin.write(escapeBytes(Buffer.from(`644 100 ${'0'.repeat(64)} ${folder}/file\nabc`)))
  await sleep(1000)
  assert.deepEqual(leftIn(folder), [`file.${child.pid}.part`])
  assert.match(await ended, /NO stall 0\n$/)
  assert.deepEqual(leftIn(folder), [])
})

test('two receivers with the same file put only a whole file in place', async () => {
  const folder = newFolder()
  const [file] = filesIn(folder, 200000)
  fs.writeFileSync(file.path, 'the file before')
  const sum = crypto.createHash('sha256').update(file.data).digest('hex')
  const message = Buffer.concat([escapeBytes(Buffer.from(`755 200000 ${sum} ${file.path}\n`)),
    escapeBytes(file.data)])
  const first = direct({folder})
  first.child.stdin.write(message.subarray(0, -10))
  await sleep(500)
  const second = direct({folder, name: 'second-receiver'})
  second.child.stdin.write(message.subarray(0, 100000))
  await sleep(500)
  assert.equal(fs.readFileSync(file.path, 'utf8'), 'the file before')
  first.child.stdin.end(Buffer.concat([message.subarray(-10), Buffer.from('END\n')]))
  assert.match(await first.ended, /OK 1\nBYE 1\n$/)
  isThere([file])
  second.child.stdin.end(Buffer.concat([message.subarray(100000), Buffer.from('END\n')]))
  assert.match(await second.ended, /OK 1\nBYE 1\n$/)
  isThere([file])
  assert.deepEqual(leftIn(folder), ['file-0'])
})

test('a copy removes the parts of a power cut and keeps the part of a receiver that runs', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 100000)
  const other = direct({folder})
  other.child.stdin.write(escapeBytes(Buffer.from(`644 100 ${'0'.repeat(64)} ${folder}/other\nabc`)))
  await sleep(500)
  for (const name of ['file-0.4000000.part', `boot.sh.${process.pid}.part`, 'hook.so.part', 'part',
    'notes.party']) fs.writeFileSync(`${folder}/${name}`, 'old')
  await copy({files, folder})
  isThere(files)
  assert.deepEqual(leftIn(folder), ['file-0', 'notes.party', `other.${other.child.pid}.part`, 'part'])
  other.child.stdin.end()
  await other.ended
})

test('the command that ends a receiver also removes its part', async () => {
  const folder = newFolder()
  const {child, ended} = direct({folder})
  child.stdin.write(escapeBytes(Buffer.from(`644 100 ${'0'.repeat(64)} ${folder}/file\nabc`)))
  await sleep(500)
  execFileSync('/box/sh', ['-c', endReceiverCommand({pid: child.pid,
    path: `${folder}/copy-receiver`, files: [{path: `${folder}/file`}]})])
  await ended
  await sleep(200)
  assert.deepEqual(leftIn(folder), [])
})

test('a receiver says that it has every byte before it says that the file is in place', async () => {
  const folder = newFolder()
  const files = filesIn(folder, 3000, 0, 700)
  const {child, ended} = direct({folder})
  for (const {path: file, data} of files) {
    const sum = crypto.createHash('sha256').update(data).digest('hex')
    child.stdin.write(escapeBytes(Buffer.from(`755 ${data.length} ${sum} ${file}\n`)))
    child.stdin.write(escapeBytes(data))
  }
  child.stdin.end('END\n')
  assert.match(await ended, /AT 3000\nOK 1\n(AT 3000\n)+OK 2\n(AT \d+\n)*AT 3700\nOK 3\nBYE 3\n$/)
})

test('a header that is wrong writes nothing', async () => {
  const sum = '0'.repeat(64)
  for (const header of ['hello', '', `644 5 ${sum} relative`, `644 x ${sum} /a`, `999 5 ${sum} /a`,
    '644 5 short /a', `644 5 ${sum} /${'a'.repeat(450)}`, 'x'.repeat(2000)]) {
    const folder = newFolder()
    const {child, ended} = direct({folder})
    child.stdin.end(`${header}\n`)
    assert.match(await ended, /NO header 0\n$/, header)
    assert.deepEqual(leftIn(folder), [])
  }
})

test('sizes around the blocks of the sum all match', async () => {
  const folder = newFolder()
  const files = filesIn(folder, ...Array.from({length: 140}, (_, at) => at), 65535, 65536, 65537)
  const {uploads} = await copy({files, folder})
  isThere(files)
  assert.equal(uploads.length, 1)
})

test('the same copy goes over SSH', async () => {
  const folder = newFolder()
  const keyFile = await ensureSshKey({mac: '0c:56:5c:00:00:01', directory: path.join(folder, 'key')})
  const server = await startSshServer({folder: temporaryFolder(), hostKeys: [newHostKey()],
    authorised: () => fs.readFileSync(`${keyFile}.pub`)})
  const shell = await openSshShell({host: '127.0.0.1', port: server.port, keyFile})
  const files = filesIn(folder, 5 * MB, 700, 6 * MB)
  const uploads = []
  await copyFiles({shell: {...shell, upload: (file) => (uploads.push(file.path), shell.upload(file))},
    receiver, files, path: `${folder}/copy-receiver`})
  isThere(files)
  assert.equal(uploads.length, 1)
  await allGone()
  await server.close()
})

test('the present way takes this long', {skip: !process.env.PAYLOAD}, async () => {
  const folder = newFolder()
  const files = ['home', 'data'].flatMap((area) => fs.readdirSync(`/payload/${area}`)
    .map((name) => ({path: `${folder}/${name}`, mode: '755', data: fs.readFileSync(`/payload/${area}/${name}`)})))
  const delay = 5
  const proxy = await startProxy(({link, pass}) =>
    link.index === 1 ? pass() : setTimeout(pass, delay))
  const fast = await copy({files, folder, port: proxy.port})
  isThere(files)
  const slow = await copy({files: files.filter(({data}) => data.length < MB), folder,
    port: proxy.port, receiver: null})
  const bytes = (list) => list.reduce((sum, {data}) => sum + data.length, 0)
  console.log(`fast: ${bytes(files)} bytes in ${fast.seconds} s; present way with ${delay} ms ` +
    `of delay: ${slow.events.at(-1).total} bytes in ${slow.seconds} s`)
  proxy.close()
})
