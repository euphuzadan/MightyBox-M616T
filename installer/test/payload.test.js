import {test} from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {missingPayloadFiles, updatesPossible, cleanRebootCommand, goodBootCopyCommand,
  REQUIRED_PAYLOAD_FILES, loadPayload, payloadVersion, embeddedPayloadModule,
  EMBEDDED_PAYLOAD_KEY} from '../src/payload.js'

const manifestOf = (names) =>
  ({built: 'now', files: Object.fromEntries(names.map((name) => [name, {md5: 'x', bytes: 1}]))})

const entry = (data) => ({md5: crypto.createHash('md5').update(data).digest('hex'), bytes: data.length})

const sample = () => {
  const files = Object.fromEntries(REQUIRED_PAYLOAD_FILES.map((name) => [name, Buffer.from(`${name}\n`)]))
  files['home/boot.sh'] = Buffer.from('#!/bin/sh\necho hi\n')
  files['data/freetvboxd'] = Buffer.from([0, 1, 2, 255])
  const manifest = {built: '2026-12-11T00:00:00.000Z',
    files: Object.fromEntries(Object.entries(files).map(([name, data]) => [name, entry(data)]))}
  return {manifest, files}
}

const evaluate = (source) => {
  const scope = {}
  new Function('globalThis', source)(scope)
  return scope[EMBEDDED_PAYLOAD_KEY]
}

test('a complete payload has the watchdog, the update script and the Alpine packages', () => {
  assert.ok(REQUIRED_PAYLOAD_FILES.includes('data/watchdog.sh'))
  assert.ok(REQUIRED_PAYLOAD_FILES.includes('home/update.sh'))
  assert.ok(REQUIRED_PAYLOAD_FILES.includes('data/apk-tools-static.apk'))
  assert.ok(REQUIRED_PAYLOAD_FILES.includes('data/alpine-keys.apk'))
  assert.deepEqual(missingPayloadFiles(manifestOf(REQUIRED_PAYLOAD_FILES)), [])
})

test('a payload without the watchdog is reported', () => {
  const names = REQUIRED_PAYLOAD_FILES.filter((name) => name !== 'data/watchdog.sh')
  assert.deepEqual(missingPayloadFiles(manifestOf(names)), ['data/watchdog.sh'])
})

test('the update key goes to the box home folder when the payload has one', () => {
  assert.equal(updatesPossible(manifestOf([...REQUIRED_PAYLOAD_FILES, 'home/update-key.pub'])), true)
  assert.equal(updatesPossible(manifestOf(REQUIRED_PAYLOAD_FILES)), false)
})

test('the restart uses the clean reboot when the box has update.sh', () => {
  const command = cleanRebootCommand({installDir: '/root/freetvbox'})
  assert.match(command, /update\.sh clean-reboot installer/)
  assert.match(command, /else setsid sh -c "sleep 2; reboot"/)
  assert.doesNotMatch(command, /poweroff/)
})

test('the installer keeps a parsed copy of boot.sh as the hook fallback', () => {
  const command = goodBootCopyCommand({installDir: '/root/freetvbox'})
  assert.match(command, /^cd \/root\/freetvbox && sh -n boot\.sh && cp boot\.sh boot\.sh\.good\.new/)
  assert.match(command, /mv boot\.sh\.good\.new boot\.sh\.good && sync$/)
})

test('the embedded module round-trips every payload file', async () => {
  const {manifest, files} = sample()
  const payload = await loadPayload({embedded: evaluate(embeddedPayloadModule({manifest, files}))})
  assert.deepEqual(payload.manifest, manifest)
  assert.deepEqual(payload.home['boot.sh'], files['home/boot.sh'])
  assert.deepEqual(payload.data.freetvboxd, files['data/freetvboxd'])
  assert.deepEqual(payload.data['freetvbox-games'], files['data/freetvbox-games'])
})

test('a damaged embedded file stops the install with advice', async () => {
  const {manifest, files} = sample()
  const embedded = evaluate(embeddedPayloadModule({manifest, files}))
  embedded.files['data/freetvboxd'] = Buffer.from([9, 9, 9, 9]).toString('base64')
  await assert.rejects(loadPayload({embedded}), (error) => /damaged/.test(error.message) && /again/.test(error.advice))
})

test('a missing embedded file stops the install', async () => {
  const {manifest, files} = sample()
  const embedded = evaluate(embeddedPayloadModule({manifest, files}))
  delete embedded.files['home/boot.sh']
  await assert.rejects(loadPayload({embedded}), /boot\.sh is damaged/)
})

test('an embedded payload without the games program is refused', async () => {
  const {manifest, files} = sample()
  delete manifest.files['data/freetvbox-games']
  delete files['data/freetvbox-games']
  await assert.rejects(loadPayload({embedded: evaluate(embeddedPayloadModule({manifest, files}))}),
    /lacks data\/freetvbox-games/)
})

test('an embedded welcome video loads with the rest of the payload', async () => {
  const {manifest, files} = sample()
  files['welcome/welcome.ts'] = Buffer.from('video')
  manifest.files['welcome/welcome.ts'] = entry(files['welcome/welcome.ts'])
  const payload = await loadPayload({embedded: evaluate(embeddedPayloadModule({manifest, files}))})
  assert.deepEqual(payload.welcome['welcome.ts'], Buffer.from('video'))
  assert.equal(payload.data['welcome.ts'], undefined)
})

test('a payload without the welcome video still loads', async () => {
  const {manifest, files} = sample()
  const payload = await loadPayload({embedded: evaluate(embeddedPayloadModule({manifest, files}))})
  assert.deepEqual(payload.welcome, {})
})

test('the version comes from the embedded payload when the computer has no payload folder', async () => {
  const {manifest, files} = sample()
  const embedded = evaluate(embeddedPayloadModule({manifest: {...manifest, version: '1.2.3'}, files}))
  assert.equal(await payloadVersion({embedded, root: '/no/payload/here'}), '1.2.3')
})

test('the version comes from the payload folder when nothing is embedded', async (t) => {
  const root = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-payload-'))
  t.after(() => fs.rm(root, {recursive: true}))
  await fs.writeFile(path.join(root, 'manifest.json'), JSON.stringify({version: '1.2.4'}))
  assert.equal(await payloadVersion({embedded: null, root}), '1.2.4')
})
