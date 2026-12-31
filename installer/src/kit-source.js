import crypto from 'node:crypto'
import {withoutBody} from './http-reply.js'

export const DEFAULT_UPDATE_SOURCE = 'https://github.com/euphuzadan/MightyBox-M616T/releases'

const DATA_DIR = '/tmp/sda1/freetvbox'
export const UPDATE_SOURCE_FILE = `${DATA_DIR}/update.source`
const SPKI_ED25519_PREFIX = Buffer.from('302a300506032b6570032100', 'hex')
const FETCH_TIMEOUT_MS = 20000

export const chooseSource = async ({shell, source, env = process.env}) => {
  const chosen = source || env.FREETVBOX_RELEASES || await boxSource(shell)
  return (safeUrl(chosen) ? chosen : DEFAULT_UPDATE_SOURCE).replace(/\/+$/, '')
}

export const chooseUpdateSource = async ({updateKeyHex, fetchImpl = fetch, ...choice}) => {
  const {source, env = process.env} = choice
  const chosen = await chooseSource(choice)
  const isFromBox = !source && !env.FREETVBOX_RELEASES
  const isKept = !isFromBox || !updateKeyHex || chosen === DEFAULT_UPDATE_SOURCE ||
    await servesSignedReleases({source: chosen, updateKeyHex, fetchImpl})
  return isKept ? {source: chosen, dropped: null}
    : {source: DEFAULT_UPDATE_SOURCE, dropped: chosen}
}

const servesSignedReleases = async ({source, updateKeyHex, fetchImpl}) => {
  try {
    const [text, signatureHex] = await Promise.all(['manifest.json', 'manifest.sig']
      .map((name) => fetchText({url: `${source}/latest/download/${name}`, fetchImpl})))
    return signedBy({text, signatureHex, updateKeyHex})
  } catch {
    return false
  }
}

export const saveUpdateSource = ({shell, source}) =>
  shell.upload({data: Buffer.from(`${source}\n`), path: UPDATE_SOURCE_FILE, mode: '644'})

export const signedBy = ({text, signatureHex, updateKeyHex}) => {
  const key = crypto.createPublicKey({key: Buffer.concat([SPKI_ED25519_PREFIX,
    Buffer.from(updateKeyHex.trim(), 'hex')]), format: 'der', type: 'spki'})
  return crypto.verify(null, Buffer.from(text), key, Buffer.from(signatureHex.trim(), 'hex'))
}

export const fetchText = async ({url, fetchImpl}) => {
  const response = await fetchImpl(url, {signal: AbortSignal.timeout(FETCH_TIMEOUT_MS)})
  await requireOk({url, response})
  return response.text()
}

export const requireOk = async ({url, response}) => {
  if (response.ok) return
  await withoutBody(response)
  throw new Error(`${url}: ${response.status}`)
}

const boxSource = async (shell) => {
  const {output} = await shell.run(`cat ${UPDATE_SOURCE_FILE} 2>/dev/null`)
  const saved = output.trim().split('\n')[0]
  // Older installations can still point to the original project.
  return /^https?:\/\/github\.com\/furey\/freetvbox(?:\/|$)/i.test(saved) ? '' : saved
}

const safeUrl = (text) => /^https?:\/\/[A-Za-z0-9:/._~-]+$/.test(text || '')
