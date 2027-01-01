import '../only-in-container.mjs'
import {execFile, execFileSync, spawn, spawnSync} from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import {promisify} from 'node:util'
import {newHostKey, startSshServer} from '../../ssh-server-fixture.js'

export const HOME = '/root/freetvbox'
export const DATA = '/tmp/sda1/freetvbox'
export const ORIGINAL = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
export const MAC = '02:00:00:00:00:77'
const COPIES = ['/dev/mmcblk0p1', '/dev/mmcblk0p2']
const RECORDER = '/var/lib/tvheadend'
const NO_LOCK_MS = 9000

export const box = {signals: new Map(), player: 'works', watched: [], tidy: 'works', tidied: [], system: null, starts: 0,
  version: () => '1.0.15', isBroken: () => false}
const running = {ssh: null, bridge: null, sockets: new Set(), streams: []}
const player = {state: 'idle', media: 'live', request: 0, tick: 0}
const hostKeys = [newHostKey()]

export const memconfig = () => fs.readFileSync(COPIES[0], 'utf8').match(/^MEMCONFIG=(.*)$/m)[1]

export const resetBox = async () => {
  await cutPower()
  for (const folder of [HOME, DATA, RECORDER]) fs.rmSync(folder, {recursive: true, force: true})
  for (const name of fs.readdirSync('/recordings')) fs.rmSync(`/recordings/${name}`, {recursive: true})
  for (const folder of [HOME, DATA, RECORDER]) fs.mkdirSync(folder, {recursive: true})
  for (const copy of COPIES) fs.writeFileSync(copy, `MEMCONFIG=${ORIGINAL}\n`)
  fs.rmSync('/pretend/reboots', {force: true})
  Object.assign(box, {signals: new Map(), player: 'works', watched: [], tidy: 'works',
    tidied: [], starts: 0})
}

export const powerOn = async () => {
  box.system = /LD_PRELOAD=/.test(memconfig()) ? 'freetvbox' : 'fetch'
  box.starts += 1
  Object.assign(player, {state: 'idle', media: 'live', request: 0, tick: 0})
  if (box.system === 'freetvbox') {
    execFileSync('sh', ['/pretend/boot-functions.sh'])
    fs.writeFileSync(`${HOME}/boot.log`, 'STARTED PID=1 WATCHDOG\n')
    fs.writeFileSync('/tmp/.freetvbox-boot-committed', '')
    if (fs.existsSync('/pretend/recorder-built')) startRecorder()
  }
  running.ssh = await startSshServer({folder: '/pretend', hostKeys, port: 22,
    authorised: () => fs.readFileSync(box.publicKey, 'utf8')})
  if (box.system === 'freetvbox' && !box.isBroken()) await startBridge()
}

export const cutPower = async () => {
  while (isRecorderRunning()) {
    spawnSync('killall', ['-9', 'tvheadend'])
    await new Promise((resolve) => setTimeout(resolve, 100))
  }
  running.sockets.forEach((socket) => socket.destroy())
  await Promise.all([running.ssh?.close(),
    running.bridge && new Promise((resolve) => running.bridge.close(resolve))])
  Object.assign(running, {ssh: null, bridge: null})
  fs.rmSync('/tmp/.freetvbox-boot-committed', {force: true})
}

export const cutAndStart = async () => {
  await cutPower()
  await powerOn()
}

export const followReboots = () => {
  fs.rmSync('/pretend/reboots', {force: true})
  let seen = 0
  let isBusy = false
  const timer = setInterval(async () => {
    const count = fs.existsSync('/pretend/reboots')
      ? fs.readFileSync('/pretend/reboots', 'utf8').split('\n').filter(Boolean).length : 0
    if (isBusy || count <= seen) return
    seen = count
    isBusy = true
    await cutAndStart()
    isBusy = false
  }, 200)
  return () => clearInterval(timer)
}

export const buildRecorder = () => {
  fs.symlinkSync('/', `${DATA}/alpine`)
  fs.writeFileSync(`${DATA}/tvheadend-admin.password`, 'pretend-password\n')
  fs.writeFileSync('/pretend/recorder-built', '')
}

export const startRecorder = () => {
  if (isRecorderRunning()) return
  spawn('tvheadend', ['-u', 'root', '-g', 'root', '-c', RECORDER, '--noacl', '--http_port', '9981'],
    {stdio: 'ignore', detached: true}).unref()
}

const isRecorderRunning = () => spawnSync('pidof', ['tvheadend']).status === 0

export const setSignals = (signals) => {
  box.signals = new Map(signals)
  fs.writeFileSync('/rig/signal.txt', signals.map(([frequency]) => `${frequency} 94 0 0\n`).join(''))
}

const startBridge = async () => {
  running.bridge = http.createServer((request, response) => {
    answer({request, response}).catch(() => response.destroy())
  })
  running.bridge.on('connection', (socket) => {
    running.sockets.add(socket)
    socket.on('close', () => running.sockets.delete(socket))
  })
  await new Promise((resolve) => running.bridge.listen(9990, '127.0.0.1', resolve))
}

const answer = async ({request, response}) => {
  const [, route, id] = request.url.split(/[/?]/)
  const send = (body, code = 200) => response.writeHead(code).end(JSON.stringify(body))
  if (route === 'status') return send({version: box.version(), mac: MAC, tuners: [1, 2, 3, 4], player: readPlayer()})
  if (route === 'lock') return send(readLock(Number(id)))
  if (route === 'mux') return streamMux({response, frequency: Number(id), stream: box.signals.get(Number(id))})
  if (route === 'watch') return watch({request, send})
  if (route === 'channels') return tidy({request, response, send})
  if (route === 'key') player.state = 'idle'
  return send({})
}

const readLock = (frequency) => box.signals.has(frequency)
  ? {frequency, locked: true, strength: 94, errors: 0, ms: 500}
  : {frequency, locked: false, strength: 0, ms: NO_LOCK_MS}

const streamMux = ({response, frequency, stream}) => {
  if (!stream || stream === 'silent') return response.writeHead(503).end('No lock\n')
  const bytes = fs.readFileSync(`/rig/${stream}.ts`)
  const chunk = 188 * 200
  let at = 0
  response.writeHead(200, {'content-type': 'video/mp2t'})
  const timer = setInterval(() => {
    response.write(bytes.subarray(at, at + chunk))
    at = at + chunk < bytes.length ? at + chunk : 0
  }, 100)
  noteStream({frequency, isOpen: true})
  response.on('close', () => {
    clearInterval(timer)
    noteStream({frequency, isOpen: false})
  })
}

const noteStream = ({frequency, isOpen}) => {
  if (isOpen) running.streams.push(frequency)
  else running.streams.splice(running.streams.indexOf(frequency), 1)
  fs.writeFileSync('/rig/streams.txt', running.streams.join('\n'))
}

const watch = async ({request, send}) => {
  const target = JSON.parse((await request.toArray()).join(''))
  const {uuid, isRecording} = {uuid: target.recording ?? target.channel, isRecording: Boolean(target.recording)}
  const reply = isRecording ? await fetch(`http://127.0.0.1:9981/dvrfile/${uuid}`) : null
  const bytes = reply?.ok ? (await reply.arrayBuffer()).byteLength : null
  box.watched.push({...target, bytes})
  if (isRecording && !bytes) return send({}, 409)
  Object.assign(player, {state: 'playing', media: isRecording ? 'recording' : 'live',
    request: player.request + 1})
  return send({})
}

const tidy = async ({request, response, send}) => {
  const {frequencies} = JSON.parse((await request.toArray()).join(''))
  box.tidied.push(frequencies)
  if (box.tidy === 'silent') return response.destroy()
  if (box.tidy !== 'works') return send({}, box.tidy)
  const strengths = frequencies.map(({frequency, strength, errors}) => `${frequency}:${strength}:${errors}`)
  const {stdout} = await promisify(execFile)('/rig/driver', ['tidy', ...strengths], {timeout: 400000})
  const answered = JSON.parse(stdout.trim().split('\n').at(-1)).tidy
  return send({}, [200, 409, 500][answered])
}

const readPlayer = () => {
  player.tick += 1
  const at = box.player === 'works' ? player.tick : 0
  return {...player, message: '', tuner: 1, video_pid: 256, video_type: 'H264', audio_pid: 257,
    audio_type: 'AC3', height: 720, pts: 0, maker_pts: [at, at], audio_status: [0], passthrough_status: [0]}
}
