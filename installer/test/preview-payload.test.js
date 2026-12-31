import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {loadPayload, REQUIRED_PAYLOAD_FILES} from '../src/payload.js'

test('the preview CLI is private and its package excludes local payloads', () => {
  const metadata = JSON.parse(fs.readFileSync(new URL('../package.json', import.meta.url), 'utf8'))
  assert.equal(metadata.private, true)
  assert.deepEqual(metadata.files.sort(), ['bin', 'src'])
})

const sandbox = (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'mightybox-payload-'))
  t.after(() => fs.rmSync(root, {recursive: true, force: true}))
  return root
}

for (const mode of ['release', 'development']) {
  test(`the preview refuses a ${mode} payload before building or replacing files`, (t) => {
    const root = sandbox(t)
    const script = 'installer/scripts/build-payload.sh'
    fs.mkdirSync(path.dirname(path.join(root, script)), {recursive: true})
    fs.copyFileSync(new URL('../scripts/build-payload.sh', import.meta.url), path.join(root, script))
    const env = {...process.env}
    delete env.FREETVBOX_PAYLOAD_FROM_BUILD
    const manifest = path.join(root, 'installer/payload/manifest.json')
    if (mode === 'development') {
      env.FREETVBOX_PAYLOAD_FROM_BUILD = '1'
      fs.mkdirSync(path.dirname(manifest))
      fs.writeFileSync(manifest, 'preserve me')
    }
    const before = fs.readdirSync(root, {recursive: true}).sort()
    const result = spawnSync('sh', [script], {cwd: root, env, encoding: 'utf8', timeout: 5000})
    assert.ifError(result.error)
    assert.equal(result.status, 1)
    assert.equal(result.stdout, '')
    assert.match(result.stderr, /^Installer payload builds are disabled for the MightyBox source preview\./)
    assert.deepEqual(fs.readdirSync(root, {recursive: true}).sort(), before)
    if (mode === 'development') assert.equal(fs.readFileSync(manifest, 'utf8'), 'preserve me')
  })
}

test('missing and incomplete payloads do not prompt a build or download', async (t) => {
  for (const embedded of [null, {manifest: {files: {}}}]) {
    await assert.rejects(loadPayload({root: sandbox(t), embedded}), (error) => {
      assert.match(error.message, /MightyBox source preview has no supported installer/)
      assert.doesNotMatch(error.message, /build-payload|download/i)
      return true
    })
  }
})

test('a damaged embedded file gives preview advice without a download prompt', async () => {
  const files = Object.fromEntries(REQUIRED_PAYLOAD_FILES.map((name) => [name, {bytes: 1}]))
  await assert.rejects(loadPayload({embedded: {manifest: {files}, files: {}}}), (error) => {
    assert.match(error.message, /damaged/)
    assert.match(error.advice, /MightyBox source preview has no supported installer/)
    assert.doesNotMatch(error.advice, /download/i)
    return true
  })
})
