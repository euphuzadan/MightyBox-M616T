import assert from 'node:assert/strict'
import {execFileSync, spawnSync} from 'node:child_process'
import crypto from 'node:crypto'
import {mkdirSync, mkdtempSync, readFileSync, readdirSync, realpathSync, rmSync, symlinkSync,
  writeFileSync} from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import test from 'node:test'
import {fileURLToPath} from 'node:url'
import {KITS, KIT_DESCRIPTOR_BYTES_LIMIT, KIT_FILE_LIMIT, gameArtName, gameArtPaths, gameArtTag,
  kitDescriptorFor, manifestFor, publicKeyHex, signManifest} from './release.mjs'
import {isUpdateKeyAllowed} from './update-key-allowed.mjs'

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const UPDATE_NAME_LIMIT = 31

const licenceFixture = (t) => {
  const folder = mkdtempSync(path.join(realpathSync(os.tmpdir()), 'mightybox-offer-'))
  t.after(() => rmSync(folder, {recursive: true, force: true}))
  const run = (out) => spawnSync('sh', ['tools/licences.sh', out], {cwd: REPO_ROOT, encoding: 'utf8'})
  return {folder, out: path.join(folder, 'licences'), run}
}

test('the source offer distinguishes RC4 from the device version and includes asset notices', (t) => {
  const {out, run} = licenceFixture(t)
  for (let attempt = 0; attempt < 2; attempt++) {
    const result = run(out)
    assert.equal(result.status, 0, result.stderr)
  }
  const offer = readFileSync(path.join(out, 'SOURCE-OFFER.txt'), 'utf8')
  const {version} = JSON.parse(readFileSync(path.join(REPO_ROOT, 'installer/package.json'), 'utf8'))
  assert.equal(offer.split('\n')[0], `MightyBox RC4 (device version ${version})`)
  assert.match(offer, /^RC4 is a source-only preview\. There is no supported MightyBox binary release\./m)
  const generated = readdirSync(out).map((name) => readFileSync(path.join(out, name)))
  for (const source of ['web-app/web/vendor/LICENSE', 'web-app/web/fonts/figtree-OFL.txt',
    'ui/fonts/OFL.txt']) {
    const notice = readFileSync(path.join(REPO_ROOT, source))
    assert.equal(generated.filter((data) => data.equals(notice)).length, 1, source)
  }
})

test('licence generation refuses unrelated files, modified notices and symlinks', (t) => {
  const {folder, out, run} = licenceFixture(t)
  const refused = (dir) => {
    const result = run(dir)
    assert.equal(result.status, 1, result.stderr)
    assert.match(result.stderr, /Unsafe licence output/)
  }
  for (const name of ['.private', 'LICENSE']) {
    const dir = path.join(folder, 'existing-' + name)
    mkdirSync(dir)
    writeFileSync(path.join(dir, name), 'original')
    refused(dir)
    assert.deepEqual(readdirSync(dir), [name])
    assert.equal(readFileSync(path.join(dir, name), 'utf8'), 'original')
  }
  const target = path.join(folder, 'keep')
  const link = path.join(folder, 'link')
  mkdirSync(target)
  symlinkSync(target, link, 'junction')
  refused(link)
  refused(path.join(link, 'child'))
  mkdirSync(out)
  symlinkSync(target, path.join(out, 'LICENSE'), 'junction')
  refused(out)
  assert.deepEqual(readdirSync(out), ['LICENSE'])
  assert.deepEqual(readdirSync(target), [])
})

const artFiles = () => gameArtPaths().map((artPath) => ({
  name: gameArtName(artPath),
  data: readFileSync(path.join(REPO_ROOT, 'ui', 'art', artPath)),
}))

const builtTag = () => {
  execFileSync('sh', ['ui/embed-game-art.sh'], {cwd: REPO_ROOT, stdio: 'ignore'})
  const header = readFileSync(path.join(REPO_ROOT, 'build/generated/game_art_pack_tag.h'), 'utf8')
  return header.match(/GAME_ART_PACK_TAG "(.+)"/)[1]
}

test('an update manifest names its game art pack', () => {
  const files = [{name: 'freetvboxd', data: Buffer.from('build')}]
  assert.equal(JSON.parse(manifestFor({version: '1.2.3', files, gameArt: 'game-art-0a1b2c3d'}))
    .game_art, 'game-art-0a1b2c3d')
  assert.equal(JSON.parse(manifestFor({version: '1.2.3', files})).game_art, undefined)
})

test('game-art kit files are the flat names of the pack list', () => {
  assert.deepEqual(KITS['game-art'].files, gameArtPaths().map((artPath) =>
    artPath.replaceAll('/', '-')))
  assert.ok(KITS['game-art'].files.includes('covers-snake-plate.jpg'))
})

test('the box limits match freetvboxd/kit_manifest.h', () => {
  const header = readFileSync(path.join(REPO_ROOT, 'freetvboxd/kit_manifest.h'), 'utf8')
  assert.equal(Number(header.match(/KIT_FILE_LIMIT (\d+)/)[1]), KIT_FILE_LIMIT)
  assert.equal(Number(header.match(/KIT_DESCRIPTOR_BYTES_LIMIT (\d+)/)[1]),
    KIT_DESCRIPTOR_BYTES_LIMIT)
  assert.ok(KITS['game-art'].files.length <= KIT_FILE_LIMIT)
})

test('game-art names fit the box file-name limit', () => {
  for (const name of KITS['game-art'].files) assert.ok(name.length <= UPDATE_NAME_LIMIT, name)
})

test('the node tag matches the tag that the build compiles in', () => {
  assert.equal(gameArtTag(artFiles()), builtTag())
})

test('a changed art file changes the tag', () => {
  const files = artFiles()
  const changed = files.map((file, index) =>
    index ? file : {...file, data: Buffer.concat([file.data, Buffer.from([0])])})
  assert.notEqual(gameArtTag(changed), gameArtTag(files))
})

test('the game-art descriptor lists every pack file with its size', () => {
  const files = artFiles()
  const tag = gameArtTag(files)
  const descriptor = JSON.parse(kitDescriptorFor({kind: 'game-art', tag, files}))
  assert.equal(descriptor.product, 'freetvbox-game-art')
  assert.equal(descriptor.tag, tag)
  assert.deepEqual(descriptor.files.map(({name}) => name), KITS['game-art'].files)
  assert.ok(descriptor.files.every(({bytes}) => bytes > 0))
  assert.ok(Buffer.byteLength(kitDescriptorFor({kind: 'game-art', tag, files})) <=
    KIT_DESCRIPTOR_BYTES_LIMIT, 'the box reads descriptors up to 40960 bytes')
})

const newKey = () => {
  const pem = crypto.generateKeyPairSync('ed25519').privateKey.export({format: 'pem', type: 'pkcs8'})
  return {pem, hex: publicKeyHex(pem)}
}

const releaseFolder = ({signer, isChanged = false}) => {
  const folder = mkdtempSync(path.join(os.tmpdir(), 'freetvbox-release-'))
  const files = [{name: 'freetvboxd', data: Buffer.from('build')}]
  const manifest = manifestFor({version: '1.2.3', files})
  writeFileSync(path.join(folder, 'freetvboxd'), isChanged ? 'changed' : 'build')
  if (!signer) return folder
  writeFileSync(path.join(folder, 'manifest.json'), manifest)
  writeFileSync(path.join(folder, 'manifest.sig'), signManifest({manifest, privateKeyPem: signer.pem}))
  return folder
}

test('only a signed release, or the holder of the signing key, puts the update key in an installer', async () => {
  const [ours, theirs] = [newKey(), newKey()]
  const allowed = (release, key) => {
    const folder = releaseFolder(release)
    const signingKeyFile = key && path.join(folder, 'key.pem')
    if (key) writeFileSync(signingKeyFile, key.pem)
    return isUpdateKeyAllowed({folder, publicKey: ours.hex, signingKeyFile})
  }
  assert.equal(await allowed({signer: ours}), true)
  assert.equal(await allowed({signer: null}), false)
  assert.equal(await allowed({signer: theirs}), false)
  assert.equal(await allowed({signer: ours, isChanged: true}), false)
  assert.equal(await allowed({signer: null}, theirs), false)
  assert.equal(await allowed({signer: null}, ours), true)
})

test('preview signing CLIs stop before accessing keys or producing artifacts', () => {
  for (const tool of ['release.mjs', 'installer-signing.mjs']) {
    for (const command of ['sign', 'keygen']) {
      const result = spawnSync(process.execPath, [path.join(REPO_ROOT, 'tools', tool), command],
        {encoding: 'utf8', env: {...process.env, FREETVBOX_SIGNING_KEY: '',
          FREETVBOX_INSTALLER_SIGNING_KEY: ''}})
      assert.equal(result.status, 1)
      assert.match(result.stderr, /signing is disabled for the MightyBox source preview/)
    }
  }
})
