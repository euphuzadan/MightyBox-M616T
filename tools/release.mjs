#!/usr/bin/env node
import crypto from 'node:crypto'
import {readFileSync} from 'node:fs'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

export const UPDATE_SET = ['freetvboxd', 'freetvbox-web', 'freetvbox-games', 'freetvbox-media',
  'freetvbox-recorder', 'start-freetvboxd.sh', 'start-alpine.sh', 'wifi-up.sh', 'watchdog.sh']
export const OPTIONAL_FILES = ['freetvbox-games', 'freetvbox-media']
export const REPOSITORY = 'furey/freetvbox'
export const GAME_ART_LIST = fileURLToPath(new URL('../ui/art/pack.txt', import.meta.url))
export const gameArtPaths = () => readFileSync(GAME_ART_LIST, 'utf8').split('\n').filter(Boolean)
export const gameArtName = (artPath) => artPath.replaceAll('/', '-')
export const gameArtTag = (files) => {
  const lines = files.map(({name, data}) => `${sha256Hex(data)} ${name}\n`).join('')
  return `game-art-${sha256Hex(lines).slice(0, 8)}`
}
export const KIT_FILE_LIMIT = 160
export const KIT_DESCRIPTOR_BYTES_LIMIT = 40960
export const KITS = {
  'voice-kit': {
    product: 'freetvbox-voice-kit',
    files: ['freetvbox-voice', 'ld-linux-armhf.so.3', 'libc.so.6', 'libm.so.6',
      'libstdc++.so.6', 'libgcc_s.so.1', 'libonnxruntime.so', 'libsherpa-onnx-c-api.so',
      'encoder_model.ort', 'decoder_model_merged.ort', 'tokens.txt', 'NOTICES.txt'],
    title: 'Freetvbox speech kit',
    notes: 'Speech kit for voice search. Freetvbox downloads it on first use.',
  },
  'tailnet-kit': {
    product: 'freetvbox-tailnet-kit',
    files: ['freetvbox-tailnet', 'NOTICES.txt'],
    title: 'Freetvbox Away from home kit',
    notes: 'Tailscale kit for Away from home. Freetvbox downloads it when you turn it on.',
  },
  'game-art': {
    product: 'freetvbox-game-art',
    files: gameArtPaths().map(gameArtName),
    title: 'Freetvbox game art pack',
    notes: 'Covers, backgrounds, titles and sounds for the built-in games. ' +
      'Freetvbox downloads it after an install or update.',
    tagPattern: /^game-art-[0-9a-f]{8}$/,
    tagFromFiles: gameArtTag,
  },
}

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const PUBLIC_KEY_FILE = path.join(REPO_ROOT, 'boot-hook', 'update-key.pub')
const GAME_ART_TAG_HEADER = path.join(REPO_ROOT, 'build', 'generated', 'game_art_pack_tag.h')
const SPKI_ED25519_PREFIX = Buffer.from('302a300506032b6570032100', 'hex')
const SIGNED_PREFIX_BYTES = 64
const SHA512_BLOCK_BYTES = 128
const OLD_VERIFIER_BAD_TAIL = {from: 112, to: 119}
const MANIFEST_NAME = 'manifest.json'
const SIGNATURE_NAME = 'manifest.sig'
const USAGE = `release.mjs: make and sign Freetvbox update releases

Usage:
  FREETVBOX_SIGNING_KEY=<path> node tools/release.mjs keygen
  FREETVBOX_SIGNING_KEY=<path> node tools/release.mjs sign <release-directory> <version>
  FREETVBOX_SIGNING_KEY=<path> node tools/release.mjs voice-kit <kit-directory> <tag>
  FREETVBOX_SIGNING_KEY=<path> node tools/release.mjs tailnet-kit <kit-directory> <tag>
  FREETVBOX_SIGNING_KEY=<path> node tools/release.mjs game-art build/game-art/<tag> <tag>

keygen writes a new private key to FREETVBOX_SIGNING_KEY (never inside the repo) and the
public key to boot-hook/update-key.pub. sign writes manifest.json and manifest.sig into the
release directory and prints the gh release command. voice-kit, tailnet-kit and game-art write
<kind>.json and <kind>.sig into the kit directory and print the gh release command for the
kit's own release, which never becomes the latest release. ui/embed-game-art.sh fills
build/game-art/<tag>, and the game-art tag comes from the SHA-256 of the files in it.`

export const manifestFor = ({version, files, gameArt}) => {
  const entries = files
    .filter(({name}) => UPDATE_SET.includes(name))
    .sort((a, b) => UPDATE_SET.indexOf(a.name) - UPDATE_SET.indexOf(b.name))
    .map(({name, data}) => ({name, sha256: sha256Hex(data), bytes: data.length}))
  const artField = KITS['game-art'].tagPattern.test(gameArt || '') ? {game_art: gameArt} : {}
  return verifiableByOldBoxes(`${JSON.stringify({product: 'freetvbox', version,
    tag: `v${version}`, ...artField, files: entries}, null, 2)}\n`)
}

export const verifiableByOldBoxes = (text) => {
  const tailOf = (candidate) =>
    (SIGNED_PREFIX_BYTES + Buffer.byteLength(candidate)) % SHA512_BLOCK_BYTES
  let padded = text
  while (tailOf(padded) >= OLD_VERIFIER_BAD_TAIL.from && tailOf(padded) <= OLD_VERIFIER_BAD_TAIL.to) {
    padded = `${padded.slice(0, -1)} \n`
  }
  return padded
}

export const kitDescriptorFor = ({kind, tag, files}) => {
  const {product, files: names} = KITS[kind]
  const entries = files
    .filter(({name}) => names.includes(name))
    .sort((a, b) => names.indexOf(a.name) - names.indexOf(b.name))
    .map(({name, data}) => ({name, sha256: sha256Hex(data), bytes: data.length}))
  return verifiableByOldBoxes(`${JSON.stringify({product, tag, files: entries}, null, 2)}\n`)
}

export const signManifest = ({manifest, privateKeyPem}) =>
  crypto.sign(null, Buffer.from(manifest), crypto.createPrivateKey(privateKeyPem)).toString('hex')

export const publicKeyHex = (privateKeyPem) =>
  crypto.createPublicKey(crypto.createPrivateKey(privateKeyPem))
    .export({format: 'der', type: 'spki'}).subarray(SPKI_ED25519_PREFIX.length).toString('hex')

export const verifyManifest = ({manifest, signatureHex, publicKeyHex: keyHex}) => {
  const key = crypto.createPublicKey({key: Buffer.concat([SPKI_ED25519_PREFIX,
    Buffer.from(keyHex.trim(), 'hex')]), format: 'der', type: 'spki'})
  return crypto.verify(null, Buffer.from(manifest), key, Buffer.from(signatureHex.trim(), 'hex'))
}

export const releaseCommand = ({version, directory, names = UPDATE_SET}) => {
  const assets = [MANIFEST_NAME, SIGNATURE_NAME, ...names]
    .map((name) => `'${path.join(directory, name)}'`).join(' ')
  return `gh release create v${version} --repo ${REPOSITORY} --title 'Freetvbox ${version}' ` +
    `--notes 'Freetvbox ${version}' ${assets}`
}

export const kitReleaseCommand = ({kind, tag, directory}) => {
  const {files, title, notes} = KITS[kind]
  const assets = [`${kind}.json`, `${kind}.sig`, ...files]
    .map((name) => `'${path.join(directory, name)}'`).join(' ')
  return `gh release create ${tag} --repo ${REPOSITORY} --title '${title} ${tag}' ` +
    `--notes '${notes}' --prerelease --latest=false ${assets}`
}

export const holdsSigningKey = ({privateKeyPem, publicKey}) => {
  try {
    return publicKeyHex(privateKeyPem) === publicKey
  } catch {
    return false
  }
}

const keygen = async () => {
  const keyFile = signingKeyFile()
  if (await exists(keyFile)) throw new Error(`${keyFile} already exists; not replacing it.`)
  const {privateKey} = crypto.generateKeyPairSync('ed25519')
  const pem = privateKey.export({format: 'pem', type: 'pkcs8'})
  await fs.mkdir(path.dirname(keyFile), {recursive: true})
  await fs.writeFile(keyFile, pem, {mode: 0o600, flag: 'wx'})
  await fs.writeFile(PUBLIC_KEY_FILE, `${publicKeyHex(pem)}\n`)
  console.log(`Private key: ${keyFile} (keep it safe and backed up; it is not in the repo)`)
  console.log(`Public key:  ${path.relative(process.cwd(), PUBLIC_KEY_FILE)} (commit this)`)
}

const sign = async ({directory, version}) => {
  if (!/^\d{1,4}\.\d{1,4}\.\d{1,4}$/.test(version || '')) throw new Error('Give a version like 0.27.0.')
  const privateKeyPem = await fs.readFile(signingKeyFile(), 'utf8')
  const publicKey = (await fs.readFile(PUBLIC_KEY_FILE, 'utf8')).trim()
  if (publicKeyHex(privateKeyPem) !== publicKey) {
    throw new Error('The signing key does not match boot-hook/update-key.pub.')
  }
  const files = await releaseFiles(directory)
  const manifest = manifestFor({version, files, gameArt: await builtGameArtTag()})
  const signatureHex = signManifest({manifest, privateKeyPem})
  if (!verifyManifest({manifest, signatureHex, publicKeyHex: publicKey})) {
    throw new Error('The new signature does not verify.')
  }
  await fs.writeFile(path.join(directory, MANIFEST_NAME), manifest)
  await fs.writeFile(path.join(directory, SIGNATURE_NAME), `${signatureHex}\n`)
  console.log(manifest)
  console.log('Publish with:')
  console.log(releaseCommand({version, directory, names: files.map(({name}) => name)}))
}

const builtGameArtTag = async () => {
  const header = await fs.readFile(GAME_ART_TAG_HEADER, 'utf8').catch(() => '')
  return (header.match(/GAME_ART_PACK_TAG "(game-art-[0-9a-f]{8})"/) || [])[1]
}

const releaseFiles = async (directory) => {
  const read = async (name) => {
    const data = await fs.readFile(path.join(directory, name)).catch((error) => {
      if (error.code === 'ENOENT' && OPTIONAL_FILES.includes(name)) return null
      throw error
    })
    return data && {name, data}
  }
  return (await Promise.all(UPDATE_SET.map(read))).filter(Boolean)
}

const signKit = async ({kind, directory, tag}) => {
  const {tagPattern = new RegExp(`^${kind}-\\d{1,4}$`), tagFromFiles} = KITS[kind]
  if (!tagPattern.test(tag || '')) {
    throw new Error(tagFromFiles
      ? 'Give the tag in build/generated/game_art_pack_tag.h.'
      : `Give a tag like ${kind}-1.`)
  }
  const privateKeyPem = await fs.readFile(signingKeyFile(), 'utf8')
  const publicKey = (await fs.readFile(PUBLIC_KEY_FILE, 'utf8')).trim()
  if (publicKeyHex(privateKeyPem) !== publicKey) {
    throw new Error('The signing key does not match boot-hook/update-key.pub.')
  }
  const files = await Promise.all(KITS[kind].files.map(async (name) =>
    ({name, data: await fs.readFile(path.join(directory, name))})))
  if (tagFromFiles && tagFromFiles(files) !== tag) {
    throw new Error(`The files in ${directory} make the tag ${tagFromFiles(files)}, not ${tag}.`)
  }
  const descriptor = kitDescriptorFor({kind, tag, files})
  if (files.length > KIT_FILE_LIMIT || Buffer.byteLength(descriptor) > KIT_DESCRIPTOR_BYTES_LIMIT) {
    throw new Error(`A kit has at most ${KIT_FILE_LIMIT} files and a ` +
      `${KIT_DESCRIPTOR_BYTES_LIMIT}-byte descriptor.`)
  }
  const signatureHex = signManifest({manifest: descriptor, privateKeyPem})
  if (!verifyManifest({manifest: descriptor, signatureHex, publicKeyHex: publicKey})) {
    throw new Error('The new signature does not verify.')
  }
  await fs.writeFile(path.join(directory, `${kind}.json`), descriptor)
  await fs.writeFile(path.join(directory, `${kind}.sig`), `${signatureHex}\n`)
  console.log(descriptor)
  console.log('Publish with:')
  console.log(kitReleaseCommand({kind, tag, directory}))
}

const signingKeyFile = () => {
  const keyFile = process.env.FREETVBOX_SIGNING_KEY
  if (!keyFile) throw new Error('Set FREETVBOX_SIGNING_KEY to the private key path.')
  const resolved = path.resolve(keyFile)
  if (resolved.startsWith(`${REPO_ROOT}${path.sep}`)) {
    throw new Error('Keep the signing key outside the repo.')
  }
  return resolved
}

const sha256Hex = (data) => crypto.createHash('sha256').update(data).digest('hex')

const exists = (file) => fs.access(file).then(() => true, () => false)

const main = async () => {
  const [command, ...rest] = process.argv.slice(2)
  if (command === 'keygen') return keygen()
  if (command === 'sign') return sign({directory: path.resolve(rest[0] || ''), version: rest[1]})
  if (KITS[command]) {
    return signKit({kind: command, directory: path.resolve(rest[0] || ''), tag: rest[1]})
  }
  console.log(USAGE)
  process.exitCode = command ? 2 : 0
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  main().catch((error) => {
    console.error(error.message)
    process.exitCode = 1
  })
}
