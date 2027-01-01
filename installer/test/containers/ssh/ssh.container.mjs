import '../only-in-container.mjs'
import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync, spawn} from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'

process.env.FREETVBOX_HOME = '/var/tmp/computer'
const {boxDirectory} = await import('../../../src/state.js')
const {ensureSshKey} = await import('../../../src/ssh-key.js')
const {knownHostsFileFor, openSshShell} = await import('../../../src/ssh.js')
const {openShell} = await import('../../../src/telnet.js')
const {connectOverSsh, stageOf} = await import('../../../src/ssh-check.js')

const MAC = '0c:56:5c:00:00:01'
const DATA = '/tmp/sda1/freetvbox'
const ROOT = `${DATA}/alpine`
const SCRIPT = process.env.START_SCRIPT ?? '/v/alpine/start-alpine.sh'
const LOGIN = '#!/bin/sh\nprintf "M616T login: "\nread -r name\nPS1="# " exec /bin/sh -i\n'
const FACTORY = ['/sbin/dropbear', '-r', '/etc/dropbear/factory_key', '-p', '22']
const BLOCKED_HOST = '127.0.0.2'
let keyFile
let telnet

const box = (command) => execFileSync('/box/sh', ['-c', command], {encoding: 'utf8',
  stdio: ['ignore', 'pipe', 'pipe']})
const quietly = (command) => { try { box(command) } catch { return } }
const start = () => {
  quietly(`sh ${DATA}/start-alpine.sh > /tmp/start.log 2>&1`)
  return fs.readFileSync('/tmp/start.log', 'utf8')
}
const startFactory = () => execFileSync(FACTORY[0], FACTORY.slice(1), {stdio: 'ignore'})
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

const stopEverything = () => {
  quietly('killall respawn.sh; killall dropbear; killall tvheadend-supervise; killall sleep')
  quietly(`iptables -F INPUT`)
  quietly(`for place in $(grep " ${ROOT}/" /proc/mounts | cut -d" " -f2 | sort -r); do umount -l $place; done`)
}

const renewKey = async () => {
  fs.mkdirSync(`${ROOT}/root/.ssh`, {recursive: true})
  fs.copyFileSync(`${keyFile}.pub`, `${ROOT}/root/.ssh/authorized_keys`)
  fs.rmSync(knownHostsFileFor(keyFile), {force: true})
}

const open = (host = '127.0.0.1') => openSshShell({host, keyFile})
const answers = () => open().then(() => true, () => false)

const check = ({host = '127.0.0.1'} = {}) => connectOverSsh({shell: telnet, host, keyFile,
  openSsh: openSshShell, renewKey, pauseMs: 200})

const stopOf = (args) => check(args).then(() => assert.fail('SSH connected'), (error) => error)

before(async () => {
  fs.copyFileSync('/factory-dropbear', '/sbin/dropbear')
  fs.chmodSync('/sbin/dropbear', 0o755)
  box('dropbearkey -t rsa -s 2048 -f /etc/dropbear/factory_key')
  keyFile = await ensureSshKey({mac: MAC, directory: boxDirectory(MAC)})
  fs.writeFileSync('/tmp/login.sh', LOGIN, {mode: 0o755})
  box('/box/busybox telnetd -p 23 -l /tmp/login.sh')
  await sleep(500)
})

beforeEach(async () => {
  telnet?.close()
  stopEverything()
  fs.rmSync(DATA, {recursive: true, force: true})
  fs.mkdirSync(DATA, {recursive: true})
  execFileSync('cp', ['-a', '/alpine-image', ROOT])
  fs.copyFileSync(SCRIPT, `${DATA}/start-alpine.sh`)
  fs.writeFileSync(`${ROOT}/usr/bin/tvheadend`, '#!/bin/sh\nexec sleep 600\n', {mode: 0o755})
  fs.rmSync('/bin/busybox', {force: true})
  fs.symlinkSync('/box/busybox', '/bin/busybox')
  fs.rmSync(portFile(), {force: true})
  await renewKey()
  telnet = await openShell({host: '127.0.0.1'})
})

after(() => {
  telnet?.close()
  stopEverything()
})

const listeningDropbear = () => box('pidof dropbear').trim().split(' ').map(Number).sort((a, b) => a - b)[0]

test('a normal start gives SSH, and a second start leaves the same dropbear alone', async () => {
  assert.match(start(), /SSH ready[^]*ALPINE_STARTED/)
  assert.ok(await answers())
  const before = listeningDropbear()
  assert.match(start(), /SSH ready/)
  assert.equal(listeningDropbear(), before)
})

test('the dropbear of the box on port 22 is stopped at each start', async () => {
  for (const time of [1, 2]) {
    startFactory()
    assert.match(start(), /SSH stopped the box dropbear on port 22\nSSH ready/, `start ${time}`)
    assert.ok(await answers(), `start ${time}`)
    stopEverything()
  }
})

test('a dropbear of the box that starts later cannot take the port', async () => {
  start()
  assert.throws(startFactory)
  await sleep(500)
  assert.ok(await answers())
})

test('a dropbear of the box that comes back by itself loses the port', async () => {
  fs.writeFileSync('/tmp/respawn.sh', `#!/bin/sh\nwhile true; do ${FACTORY.join(' ')} -F; sleep 1; done\n`,
    {mode: 0o755})
  spawn('/tmp/respawn.sh', {detached: true, stdio: 'ignore'}).unref()
  await sleep(500)
  start()
  await sleep(2500)
  assert.ok(await answers())
})

test('the repair over Telnet replaces the dropbear of the box, whose host key was saved', async () => {
  start()
  box('killall dropbear')
  await sleep(300)
  startFactory()
  assert.equal(await answers(), false)
  assert.ok(fs.existsSync(knownHostsFileFor(keyFile)))
  await check()
  assert.ok(await answers())
})

test('the repair starts a dropbear that is not running', async () => {
  start()
  box('killall dropbear')
  await check()
  assert.ok(await answers())
})

test('the repair fixes a key that dropbear refuses for its owner or rights', async () => {
  start()
  box(`chown 1000:1000 ${ROOT}/root; chmod 777 ${ROOT}/root/.ssh; chmod 666 ${ROOT}/root/.ssh/authorized_keys`)
  assert.equal(await answers(), false)
  await check()
  assert.ok(await answers())
})

test('commands work when the BusyBox of the box has no env', async () => {
  fs.rmSync('/bin/busybox')
  fs.writeFileSync('/bin/busybox', '#!/bin/sh\necho "env: applet not found" >&2\nexit 127\n', {mode: 0o755})
  assert.match(start(), /SSH commands on the box use the plain shell/)
  const shell = await open()
  assert.deepEqual(await shell.run('[ -d /alpine-image ] && echo "$PATH $LD_LIBRARY_PATH"'), {code: 0,
    output: '/sbin:/usr/sbin:/bin:/usr/bin:/home/hybroad/bin /lib:/usr/lib:/home/hybroad/lib'})
})

test('a dropbear that cannot start is named, with its own words', async () => {
  fs.writeFileSync(`${ROOT}/usr/sbin/dropbear`, '#!/bin/sh\necho "no such library"\nexit 1\n', {mode: 0o755})
  assert.match(start(), /SSH not started: no such library/)
  const stop = await stopOf()
  assert.equal(stop.sshCause, 'not-running')
  assert.match(stop.sshLines.join('\n'), /LOG no such library/)
})

test('another program on port 22 is left alone and named', async (t) => {
  const server = net.createServer((socket) => socket.end()).listen(22, '0.0.0.0')
  t.after(() => server.close())
  await sleep(100)
  assert.match(start(), /SSH port 22 is used by node/)
  const stop = await stopOf()
  assert.equal(stop.sshCause, 'port-taken')
  assert.match(stop.sshLines.join('\n'), /LISTENS box node/)
  assert.ok(server.listening)
})

const portFile = () => `${boxDirectory(MAC)}/ssh-port`
const drop = (port) => box(`iptables -A INPUT -p tcp --dport ${port} -d ${BLOCKED_HOST} -j DROP`)

test('with port 22 dropped, the install goes on over the second port, also after a restart', async () => {
  start()
  drop(22)
  const startedAt = Date.now()
  await check({host: BLOCKED_HOST})
  assert.ok(Date.now() - startedAt < 180000, `${Date.now() - startedAt} ms`)
  assert.equal(fs.readFileSync(portFile(), 'utf8').trim(), '9922')
  assert.equal((await (await open(BLOCKED_HOST)).run('echo here')).output, 'here')
  box('killall dropbear')
  startFactory()
  assert.match(start(), /SSH ready\nSSH second port ready/)
  assert.equal((await (await open(BLOCKED_HOST)).run('echo here')).output, 'here')
})

test('with both ports dropped the second dropbear goes away, and the cause is a blocked port', async () => {
  start()
  drop(22)
  drop(9922)
  const stop = await stopOf({host: BLOCKED_HOST})
  assert.equal(stop.sshCause, 'blocked')
  const lines = stop.sshLines.join('\n')
  assert.match(lines, /First try: no-connection/)
  assert.match(lines, /BANNER SSH-2\.0-dropbear/)
  assert.match(lines, /HOST_SHELL works/)
  assert.match(lines, /SSH second port closed/)
  assert.equal(fs.existsSync(`${DATA}/ssh-second-port`), false)
  assert.equal(fs.existsSync(portFile()), false)
  assert.doesNotMatch(start(), /second port/)
})

test('a dropbear that takes the connection and never answers is named', async () => {
  start()
  box('killall -STOP dropbear')
  const error = await open().catch((reason) => reason)
  assert.equal(await stageOf({error, host: '127.0.0.1', timeoutMs: 2000}), 'no-banner')
  box('killall -CONT dropbear')
})

test('a login whose command hangs is named, and the repair writes a shell that works', async () => {
  start()
  fs.writeFileSync(`${ROOT}/usr/bin/host-shell`, '#!/bin/sh\nexec sleep 100\n', {mode: 0o755})
  const error = await open().catch((reason) => reason)
  assert.equal(await stageOf({error, host: '127.0.0.1'}), 'commands-hang')
  assert.match(box(`sh ${DATA}/start-alpine.sh ssh-state`), /HOST_SHELL fails/)
  await check()
  assert.ok(await answers())
})

test('the state has no key, password option or address of a login', async () => {
  execFileSync(FACTORY[0], [...FACTORY.slice(1, 3), '-p', '2222', '-W', '24576'], {stdio: 'ignore'})
  start()
  box(`sh ${DATA}/start-alpine.sh ssh-repair`)
  assert.ok(await answers())
  const state = box(`sh ${DATA}/start-alpine.sh ssh-state`)
  assert.match(state, /PROCESS freetvbox \/usr\/sbin\/dropbear -R -s -g -p 22 -E/)
  assert.match(state, /PROCESS box \/sbin\/dropbear -r \.\.\. -p 2222 -W \.\.\./)
  assert.match(state, /LOG .*auth succeeded/)
  assert.doesNotMatch(state, /SHA256|AAAA|127\.0\.0\.1:/)
})
