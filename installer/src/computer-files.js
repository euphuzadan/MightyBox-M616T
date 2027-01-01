import fs from 'node:fs/promises'
import path from 'node:path'
import {LOGIN_FILES} from './made-files.js'
import {STATE_ROOT, isMac} from './state.js'

const LEFTOVER_FILES = ['id_ed25519.new', 'box.json.tmp', 'fingerprint.json', 'restart-asked.json']
const PROOFS = ['cable', 'wifi']
const ART_FOLDER = /^game-art-[0-9a-f]{8}$/
const ART_FILE = /^[A-Za-z0-9][A-Za-z0-9._-]*\.jpg(\.part)?$/

export const cleanUpComputer = async ({mac, proof, root = STATE_ROOT}) => {
  requireProof({mac, proof})
  const folder = path.join(root, 'boxes', mac.replace(/:/g, '-'))
  const login = await deleteFiles({folder, names: [...LEFTOVER_FILES, ...LOGIN_FILES]})
  await removeIfEmpty(path.join(folder, 'kept'))
  await removeIfEmpty(folder)
  await removeIfEmpty(path.join(root, 'boxes'))
  const art = await deleteGameArt({root})
  return {loginDeleted: login, artDeleted: art, settingsKept: await hasSettingsCopy({folder})}
}

const requireProof = ({mac, proof}) => {
  if (!isMac(mac)) throw new Error('No box was named, so nothing was deleted.')
  if (proof?.mac?.toLowerCase() === mac.toLowerCase() && PROOFS.includes(proof.by)) return
  throw new Error('Nothing shows that the box is back on Fetch, so nothing was deleted.')
}

const deleteGameArt = async ({root}) => {
  const cache = path.join(root, 'cache', 'game-art')
  let deleted = true
  for (const tag of (await namesIn(cache)).filter((name) => ART_FOLDER.test(name))) {
    const folder = path.join(cache, tag)
    const names = (await namesIn(folder)).filter((name) => ART_FILE.test(name))
    deleted = await deleteFiles({folder, names}) && deleted
    await removeIfEmpty(folder)
  }
  await removeIfEmpty(cache)
  await removeIfEmpty(path.join(root, 'cache'))
  return deleted
}

const deleteFiles = async ({folder, names}) => {
  const results = await Promise.all(names.map((name) =>
    fs.rm(path.join(folder, name), {force: true}).then(() => true, () => false)))
  return results.every(Boolean)
}

const hasSettingsCopy = async ({folder}) =>
  (await namesIn(path.join(folder, 'kept'))).some((name) => /^\d+$/.test(name))

const removeIfEmpty = (folder) => fs.rmdir(folder).catch(() => {})

const namesIn = (folder) => fs.readdir(folder).catch(() => [])
