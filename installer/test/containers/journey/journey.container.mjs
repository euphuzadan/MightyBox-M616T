import '../only-in-container.mjs'
import {test, before, beforeEach, after, afterEach} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs'
import http from 'node:http'
import {DATA, HOME, MAC, ORIGINAL, box, buildRecorder, cutAndStart, followReboots, memconfig, powerOn,
  resetBox, setSignals, startRecorder} from '../no-signal/pretend-box.mjs'
import {makeStream} from '../../../../tvh-test/weak-scan/tools.mjs'
import {goodBackup} from '../../backup-fixtures.js'

const HOST = '127.0.0.1'
const AUTHORISED = '/root/.ssh/authorized_keys'
const OUR_SOURCE = 'https://github.com/euphuzadan/MightyBox-M616T/releases'
const OUR_KEY = fs.readFileSync('/v/boot-hook/update-key.pub', 'utf8')
const [SEVEN, NINE] = [177500000, 191500000]
const RECORDING = '/recordings/Family show.ts'

const computerWith = async ({name, sources, person}) => {
  const [folder, home] = [`/computers/${name}`, `/var/tmp/${person}`]
  fs.mkdirSync('/computers', {recursive: true})
  if (!fs.existsSync(folder)) fs.cpSync(sources, folder, {recursive: true, filter: (from) => !/installer\/payload/.test(from)})
  process.env.FREETVBOX_HOME = home
  const load = (file) => import(`${folder}/src/${file}`)
  const [state, sshKey, installer, tvh, backup] = [await load('state.js'), await load('ssh-key.js'),
    await load('install.js'), await load('tvheadend.js'), await load('backup-file.js')]
  return {home, state, sshKey, installer, tvh, backup}
}

const computers = {}
const has = (file) => fs.existsSync(file)
const read = (file) => has(file) ? fs.readFileSync(file, 'utf8') : null
const script = (text) => Buffer.from(`#!/bin/sh\n${text}\n`)
const hexKey = ({publicKey}) => publicKey.export({format: 'der', type: 'spki'}).subarray(12).toString('hex')
const forkKey = crypto.generateKeyPairSync('ed25519')

const payloadOf = ({version, key = null, root = '/v', program = 'exit 0'}) => ({
  manifest: {built: 'now', version, files: {}}, compat: {}, copy: {}, welcome: {},
  home: {'boot.sh': Buffer.concat([fs.readFileSync(`${root}/boot-hook/boot.sh`), Buffer.from(`\n# ${version}\n`)]),
    'update.sh': script('/pretend/reboot'), 'uninstall.sh': fs.readFileSync(`${root}/boot-hook/uninstall.sh`),
    'kit-key.pub': Buffer.from(OUR_KEY), ...(key && {'update-key.pub': Buffer.from(key)})},
  data: {'start-alpine.sh': script('echo ALPINE_STARTED'), freetvboxd: script(`# version ${version}\n${program}`)}})

const look = async () => {
  const isInstalled = has(`${HOME}/boot.sh`)
  return {mac: MAC, installed: isInstalled, tuners: 4, firmware: {id: 'known', name: 'M616T'}, hashes: {a: '1'},
    phoenix: null, identity: {model: 'M616T', chips: ['brcm,bcm7439b0'], boltVersion: '1.29.2685', tuners: 4,
      factoryVersion: '1.0.1832'}, dataExisted: isInstalled, homeExisted: isInstalled, legacyHome: false,
    legacyData: false, original: ORIGINAL, environment: {MEMCONFIG: memconfig()},
    storage: {ok: true, freeGb: 500, sizeGb: 900, oldRecordings: 0}}
}

const PRETEND_STEPS = {
  'Copy game art': () => null,
  'Set up voice search if the box has Bluetooth (downloads about 76 MB)': () => null,
  'Build Alpine Linux on the box (downloads about 58 MB)': () => {
    if (!has(`${DATA}/alpine`)) buildRecorder()
    startRecorder()
    return {isUpdated: true}
  },
}

const installFrom = async ({computer, payload, options = {}, more = {}, steps = {}}) => {
  const info = []
  const say = (text) => {
    info.push(text)
    if (process.env.VERBOSE) console.log(text)
  }
  const ui = {info: say, warn: say, title: say, note: say, line: () => {}, table: () => {},
    interactive: () => false, confirm: async () => true,
    step: async (label, work) => {
      say(`… ${label}`)
      return (steps[label] ?? PRETEND_STEPS[label] ?? work)()
    }}
  const result = await computer.installer.install({host: HOST, mac: MAC, ui, look,
    readPayload: async () => payload, options: {chosen: null, region: 'au', skipInternetCheck: true,
      skipRecordingTest: true, skipRebootTest: true, ...options}, ...more}).catch((error) => ({error}))
  assert.equal(result.error, undefined, `${result.error?.stack}\n${info.join('\n')}`)
  return info
}

const startRelease = async () => {
  const {ours} = computers
  await ours.state.saveBoxState({mac: MAC, state: {mac: MAC, address: HOST}})
  box.publicKey = `${await ours.sshKey.ensureSshKey({mac: MAC})}.pub`
  await resetBox()
  setSignals([[SEVEN, 'seven'], [NINE, 'nine']])
  await powerOn()
  const connect = (await import('/computers/ours/src/ssh.js')).openSshShell
  await installFrom({computer: ours, payload: payloadOf({version: '1.0.14', key: OUR_KEY, root: '/release'}),
    more: {connect: () => connect({host: HOST, keyFile: box.publicKey.replace(/\.pub$/, '')})}})
  box.publicKey = AUTHORISED
  await cutAndStart()
}

const client = () => computers.ours.tvh.createClient({url: `http://${HOST}:9981`})
const grid = async (path) => (await client().call(`${path}?limit=500`)).entries

const useTheBox = async () => {
  const {tvh} = computers.ours
  await tvh.waitForTvheadend({client: client()})
  const [channel] = await grid('channel/grid')
  fs.writeFileSync(RECORDING, 'family video')
  const at = Math.floor(Date.now() / 1000) - 7200
  await client().call('dvr/entry/create', {conf: JSON.stringify({enabled: true, title: {eng: 'Family show'},
    start: at, stop: at + 1800, channelname: channel.name, files: [{filename: RECORDING, size: 12}]})})
  await client().call('dvr/autorec/create', {conf: JSON.stringify({enabled: true, name: 'Weekly show',
    title: 'Weekly show', channel: channel.uuid})})
  for (const [name, text] of Object.entries(OWN_FILES)) fs.writeFileSync(`${DATA}/${name}`, text)
  await new Promise((resolve) => setTimeout(resolve, 3000))
}

const OWN_FILES = {'settings.conf': 'clock=24\nvolume=5\n', 'favourites.txt': 'one\t7\t7 HD\n',
  'remote-keys.txt': 'up\t0000c200\n', 'developer-keys': 'pretend key\n', 'web-app-tokens': 'phone\n'}

const thingsOfThePerson = async () => {
  await computers.ours.tvh.waitForTvheadend({client: client()})
  return {channels: (await grid('channel/grid')).map(({uuid, name}) => [uuid, name]).sort(),
    recordings: (await grid('dvr/entry/grid')).map(({uuid, disp_title: title, filename}) => [uuid, title, filename]).sort(),
    series: (await grid('dvr/autorec/grid')).map(({uuid, name, channel}) => [uuid, name, channel]).sort(),
    video: read(RECORDING),
    files: Object.fromEntries(Object.keys(OWN_FILES).map((name) => [name, read(`${DATA}/${name}`)]))}
}

const nothingLost = async (expected) => {
  await cutAndStart()
  assert.equal(box.system, 'freetvbox')
  assert.deepEqual(await thingsOfThePerson(), expected)
}

const version = () => /version (\S+)/.exec(read(`${DATA}/freetvboxd`) ?? '')?.[1]
const updates = () => ({key: read(`${HOME}/update-key.pub`), source: read(`${DATA}/update.source`)?.trim()})

let stopFollowing = () => {}
let forkServer

before(async () => {
  computers.ours = await computerWith({name: 'ours', sources: '/release/installer', person: 'owner'})
  computers.next = await computerWith({name: 'next', sources: '/v/installer', person: 'owner'})
  computers.other = await computerWith({name: 'other', sources: '/v/installer', person: 'friend'})
  computers.unknown = await computerWith({name: 'unknown', sources: '/v/installer', person: 'nobody'})
  makeStream({name: 'seven', tsid: 1282, services: ['7', '7two'], lcns: [7, 72]})
  makeStream({name: 'nine', tsid: 1056, services: ['9'], lcns: [9]})
  box.version = () => version() ?? '1.0.14'
  box.isBroken = () => /BROKEN/.test(read(`${DATA}/freetvboxd`) ?? '')
  const manifest = '{"version": "2.0.1"}'
  forkServer = http.createServer((request, response) => response.end(request.url.endsWith('.sig')
    ? crypto.sign(null, Buffer.from(manifest), forkKey.privateKey).toString('hex') : manifest))
  await new Promise((resolve) => forkServer.listen(8099, HOST, resolve))
})

beforeEach(async () => {
  for (const name of ['owner', 'friend', 'nobody']) fs.rmSync(`/var/tmp/${name}`, {recursive: true, force: true})
  fs.rmSync('/pretend/recorder-built', {force: true})
  fs.rmSync('/root/.ssh', {recursive: true, force: true})
  stopFollowing = followReboots()
})

afterEach(() => stopFollowing())

after(() => forkServer.close())

const FORKS = {
  'with a plain number and its own update server': {version: '2.0.0', key: hexKey(forkKey),
    options: {updateSource: `http://${HOST}:8099/releases`}},
  'with a plain number and the default settings': {version: '2.0.0', key: null, options: {}},
  'with its own version name': {version: '1.0.15-custom', key: null, options: {}},
}

for (const [what, fork] of Object.entries(FORKS)) {
  test(`1.0.14, a fork ${what}, and back`, async () => {
    const {next} = computers
    await startRelease()
    await useTheBox()
    const before = await thingsOfThePerson()
    assert.deepEqual([before.channels.length, before.recordings.length, before.series.length], [3, 1, 1])
    assert.deepEqual(updates(), {key: OUR_KEY, source: OUR_SOURCE})
    await installFrom({computer: next, payload: payloadOf(fork), options: fork.options})
    assert.equal(version(), fork.version)
    assert.deepEqual(updates(), {key: fork.key, source: fork.options.updateSource ?? OUR_SOURCE})
    await nothingLost(before)
    const said = await installFrom({computer: next, payload: payloadOf({version: '1.0.15', key: OUR_KEY}),
      more: {readNewest: async () => '1.0.15'}})
    assert.match(said.join('\n'), new RegExp(`another version of Freetvbox \\(${fork.version}\\)`))
    assert.equal(version(), '1.0.15')
    assert.deepEqual(updates(), {key: OUR_KEY, source: OUR_SOURCE})
    assert.match(read(`${HOME}/boot.sh`), /# 1\.0\.15\n$/)
    await nothingLost(before)
  })
}

const COMES_BACK = 'Wait for the box to come back on the network'

const cannotOpen = (computer) => assert.rejects(computer.installer.connectToBox({host: HOST}))

const comeBackWith = async (computer) => {
  await installFrom({computer, payload: payloadOf({version: '1.0.15', key: OUR_KEY})})
  assert.equal(version(), '1.0.15')
}

const usedRelease = async () => {
  await startRelease()
  await useTheBox()
  const keyFile = `${computers.ours.state.boxDirectory(MAC)}/id_ed25519`
  const {openSshShell} = await import('/computers/other/src/ssh.js')
  return {before: await thingsOfThePerson(), paired: () => openSshShell({host: HOST, keyFile})}
}

test('a fork from another computer that never starts: the first computer brings Freetvbox back', async () => {
  const {next, other, unknown} = computers
  const {before, paired} = await usedRelease()
  const stop = async () => { throw new Error('stopped') }
  await assert.rejects(installFrom({computer: other, more: {connect: paired}, steps: {[COMES_BACK]: stop},
    payload: payloadOf({version: '2.0.0', program: '# BROKEN'})}), /stopped/)
  await waitFor(() => has('/pretend/reboots') && box.isBroken())
  await cutAndStart()
  await cannotOpen(unknown)
  await comeBackWith(next)
  await nothingLost(before)
})

const pairWithCode = async (computer) => {
  await computer.state.saveBoxState({mac: MAC, state: {mac: MAC, rootPassword: 'pretend-password'}})
  fs.copyFileSync(`${await computer.sshKey.ensureSshKey({mac: MAC})}.pub`, AUTHORISED)
}

test('a fork from another computer that breaks later: that computer brings Freetvbox back', async () => {
  const {other, unknown} = computers
  const {before} = await usedRelease()
  await pairWithCode(other)
  await installFrom({computer: other, payload: payloadOf({version: '2.0.0'})})
  fs.appendFileSync(`${DATA}/freetvboxd`, '# BROKEN\n')
  await cutAndStart()
  await cannotOpen(unknown)
  await comeBackWith(other)
  await nothingLost(before)
})

test('a backup from a fork opens in the installer when the format is the same', async () => {
  const file = '/var/tmp/fork-backup.json'
  const save = (backup) => fs.writeFileSync(file, JSON.stringify(backup))
  save({...goodBackup(), freetvbox: '2.0.0-custom'})
  assert.ok(await computers.next.backup.readBackupFile(file))
  save({...goodBackup(), freetvbox: '2.0.0-custom', version: 2})
  await assert.rejects(computers.next.backup.readBackupFile(file), /newer version/)
})

const waitFor = async (isDone, seconds = 60) => {
  for (let at = 0; at < seconds * 5; at++) {
    if (await isDone()) return
    await new Promise((resolve) => setTimeout(resolve, 200))
  }
  assert.fail(`waited ${seconds} s`)
}
