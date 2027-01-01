import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {manifestFor, signManifest, publicKeyHex, kitDescriptorFor, KITS, gameArtName, gameArtPaths,
  gameArtTag, UPDATE_SET} from '../../tools/release.mjs'

const HERE = path.dirname(fileURLToPath(import.meta.url))
const PKCS8_ED25519_PREFIX = '302e020100300506032b657004220420'
const TEST_SEED = '9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60'

const privateKeyPem = crypto.createPrivateKey({key: Buffer.from(PKCS8_ED25519_PREFIX + TEST_SEED,
  'hex'), format: 'der', type: 'pkcs8'}).export({format: 'pem', type: 'pkcs8'})
const files = [
  {name: 'freetvboxd', data: Buffer.from('freetvboxd test build\n')},
  {name: 'watchdog.sh', data: Buffer.from('#!/bin/sh\n')},
]
const valid = manifestFor({version: '9.9.9', files})
const custom = (fields) => `${JSON.stringify({product: 'freetvbox', version: '9.9.9',
  tag: 'v9.9.9', files: JSON.parse(valid).files, ...fields}, null, 2)}\n`
const fixtures = {
  valid,
  unknown_file: custom({files: [...JSON.parse(valid).files,
    {name: 'evil', sha256: 'a'.repeat(64), bytes: 1}]}),
  wrong_tag: custom({tag: 'v1.0.0'}),
  wrong_product: custom({product: 'other'}),
  short_version: custom({version: '9.9', tag: 'v9.9'}),
  no_freetvboxd: custom({files: JSON.parse(valid).files.filter(({name}) => name !== 'freetvboxd')}),
  path_name: custom({files: [...JSON.parse(valid).files,
    {name: '../watchdog.sh', sha256: 'a'.repeat(64), bytes: 1}]}),
  boot_file: custom({files: [...JSON.parse(valid).files,
    {name: 'boot.sh', sha256: 'a'.repeat(64), bytes: 10}]}),
  updater_file: custom({files: [...JSON.parse(valid).files,
    {name: 'update.sh', sha256: 'a'.repeat(64), bytes: 10}]}),
  games_runner: custom({files: [...JSON.parse(valid).files,
    {name: 'freetvbox-games', sha256: 'a'.repeat(64), bytes: 10}]}),
  too_big: custom({files: [{...JSON.parse(valid).files[0], bytes: 33 * 1024 * 1024}]}),
  full_set: manifestFor({version: '9.9.9',
    files: UPDATE_SET.map((name) => ({name, data: Buffer.from(`${name} test\n`)}))}),
  with_game_art: manifestFor({version: '9.9.9', files, gameArt: 'game-art-0a1b2c3d'}),
  bad_game_art: custom({game_art: '../game-art'}),
}
const testFiles = (kind) =>
  KITS[kind].files.map((name) => ({name, data: Buffer.from(`${name} test\n`)}))
const validKit = kitDescriptorFor({kind: 'voice-kit', tag: 'voice-kit-1',
  files: testFiles('voice-kit')})
const validTailnetKit = kitDescriptorFor({kind: 'tailnet-kit', tag: 'tailnet-kit-3',
  files: testFiles('tailnet-kit')})
const customKit = (fields) => `${JSON.stringify({product: 'freetvbox-voice-kit', tag: 'voice-kit-1',
  files: JSON.parse(validKit).files, ...fields}, null, 2)}\n`
const nextArtKit = (fields) => `${JSON.stringify({product: 'freetvbox-game-art',
  tag: 'game-art-0a1b2c3d', ...fields}, null, 2)}\n`
const kitFixtures = {
  kit_valid: validKit,
  kit_wrong_tag: customKit({tag: 'voice-kit-2'}),
  kit_wrong_product: customKit({product: 'freetvbox'}),
  kit_unknown_file: customKit({files: [...JSON.parse(validKit).files,
    {name: 'evil', sha256: 'a'.repeat(64), bytes: 1}]}),
  kit_path_name: customKit({files: [...JSON.parse(validKit).files.slice(1),
    {name: '../freetvbox-voice', sha256: 'a'.repeat(64), bytes: 1}]}),
  kit_missing_file: customKit({files: JSON.parse(validKit).files.slice(1)}),
  kit_too_big: customKit({files: [{...JSON.parse(validKit).files[0], bytes: 64 * 1024 * 1024},
    ...JSON.parse(validKit).files.slice(1)]}),
  tailnet_kit_valid: validTailnetKit,
  next_art_valid: nextArtKit({files: [{name: 'covers-new-plate.jpg', sha256: 'b'.repeat(64),
    bytes: 4}]}),
  next_art_path_name: nextArtKit({files: [{name: '../boot.sh', sha256: 'b'.repeat(64),
    bytes: 4}]}),
  next_art_tag_name: nextArtKit({files: [{name: 'kit.tag', sha256: 'b'.repeat(64), bytes: 4}]}),
}
const lines = [
  `static const char *const fixture_public_key = "${publicKeyHex(privateKeyPem)}";`,
  `static const char *const fixture_freetvboxd = ${JSON.stringify(files[0].data.toString())};`,
]
for (const [name, manifest] of Object.entries({...fixtures, ...kitFixtures})) {
  lines.push(`static const char *const fixture_${name} = ${JSON.stringify(manifest)};`)
  lines.push(`static const char *const fixture_${name}_signature = ` +
    `"${signManifest({manifest, privateKeyPem})}";`)
}
const writeHeader = async (target, headerLines) => {
  const staged = `${target}.${process.pid}.tmp`
  await fs.writeFile(staged, `${headerLines.join('\n')}\n`)
  await fs.rename(staged, target)
}

const gameArtFixture = async () => {
  const files = await Promise.all(gameArtPaths().map(async (artPath) => ({
    name: gameArtName(artPath),
    data: await fs.readFile(path.join(HERE, '..', '..', 'ui', 'art', artPath)),
  })))
  const tag = gameArtTag(files)
  const descriptor = kitDescriptorFor({kind: 'game-art', tag, files})
  const [first, ...others] = JSON.parse(descriptor).files
  const odd = Buffer.from('odd\n')
  const oddFirst = {...first, sha256: crypto.createHash('sha256').update(odd).digest('hex'),
    bytes: odd.length}
  const oddDescriptor = `${JSON.stringify({...JSON.parse(descriptor),
    files: [oddFirst, ...others]}, null, 2)}\n`
  return [
    `static const char *const fixture_public_key = "${publicKeyHex(privateKeyPem)}";`,
    `static const char *const fixture_game_art_kit = ${JSON.stringify(descriptor)};`,
    `static const char *const fixture_game_art_kit_signature = ` +
      `"${signManifest({manifest: descriptor, privateKeyPem})}";`,
    `static const char *const fixture_game_art_odd_kit = ${JSON.stringify(oddDescriptor)};`,
    `static const char *const fixture_game_art_odd_kit_signature = ` +
      `"${signManifest({manifest: oddDescriptor, privateKeyPem})}";`,
  ]
}

await writeHeader(path.join(HERE, 'update_fixtures.h'), lines)
const gameArtTarget = process.argv[2]
if (gameArtTarget) await writeHeader(gameArtTarget, await gameArtFixture())
