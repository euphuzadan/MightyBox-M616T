#!/usr/bin/env node
import crypto from 'node:crypto'
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {holdsSigningKey, verifyManifest} from './release.mjs'

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')

export const isUpdateKeyAllowed = async ({folder, publicKey, signingKeyFile = null}) =>
  await isSignedRelease({folder, publicKey}) || holdsSigningKey({publicKey,
    privateKeyPem: signingKeyFile && await fs.readFile(signingKeyFile, 'utf8').catch(() => null)})

const isSignedRelease = async ({folder, publicKey}) => {
  try {
    const manifest = await fs.readFile(path.join(folder, 'manifest.json'), 'utf8')
    const signatureHex = await fs.readFile(path.join(folder, 'manifest.sig'), 'utf8')
    if (!verifyManifest({manifest, signatureHex, publicKeyHex: publicKey})) return false
    const matches = await Promise.all(JSON.parse(manifest).files.map(async ({name, sha256}) =>
      sha256Hex(await fs.readFile(path.join(folder, name))) === sha256))
    return matches.every(Boolean)
  } catch {
    return false
  }
}

const sha256Hex = (data) => crypto.createHash('sha256').update(data).digest('hex')

const main = async () => {
  const publicKey = (await fs.readFile(path.join(REPO_ROOT, 'boot-hook', 'update-key.pub'), 'utf8')).trim()
  const isAllowed = await isUpdateKeyAllowed({folder: process.argv[2], publicKey,
    signingKeyFile: process.env.FREETVBOX_SIGNING_KEY})
  process.exitCode = isAllowed ? 0 : 1
}

if (process.argv[1] === fileURLToPath(import.meta.url)) await main()
