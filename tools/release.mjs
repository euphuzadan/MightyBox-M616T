#!/usr/bin/env node
import crypto from 'node:crypto'
import {readFileSync} from 'node:fs'
import {fileURLToPath} from 'node:url'

export const UPDATE_SET = ['freetvboxd', 'freetvbox-web', 'freetvbox-games', 'freetvbox-media',
  'freetvbox-recorder', 'start-freetvboxd.sh', 'start-alpine.sh', 'wifi-up.sh', 'watchdog.sh']
export const OPTIONAL_FILES = ['freetvbox-games', 'freetvbox-media']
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

const SPKI_ED25519_PREFIX = Buffer.from('302a300506032b6570032100', 'hex')
const SIGNED_PREFIX_BYTES = 64
const SHA512_BLOCK_BYTES = 128
const OLD_VERIFIER_BAD_TAIL = {from: 112, to: 119}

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

export const holdsSigningKey = ({privateKeyPem, publicKey}) => {
  try {
    return publicKeyHex(privateKeyPem) === publicKey
  } catch {
    return false
  }
}

const sha256Hex = (data) => crypto.createHash('sha256').update(data).digest('hex')

// Keep the pure helpers available to fixture builders. This preview cannot issue releases.
if (process.argv[1] === fileURLToPath(import.meta.url)) {
  console.error('Release signing is disabled for the MightyBox source preview.')
  process.exitCode = 1
}
