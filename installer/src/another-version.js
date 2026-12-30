import {DEFAULT_UPDATE_SOURCE, fetchText, signedBy} from './kit-source.js'
import {kitKeyOf, loadPayload} from './payload.js'
import {isNewerVersion} from './uninstall-target.js'

export const isAnotherVersion = ({version, newest = null}) => Boolean(version) &&
  (!PLAIN_VERSION.test(version) || Boolean(newest && isNewerVersion(version, newest)))

export const newestRelease = async ({fetchImpl = fetch, readKey = installerKey} = {}) => {
  try {
    const [text, signatureHex, updateKeyHex] = await Promise.all([
      fetchText({url: `${NEWEST}/manifest.json`, fetchImpl}),
      fetchText({url: `${NEWEST}/manifest.sig`, fetchImpl}), readKey()])
    const {version} = signedBy({text, signatureHex, updateKeyHex}) ? JSON.parse(text) : {}
    return PLAIN_VERSION.test(version ?? '') ? version : null
  } catch {
    return null
  }
}

const PLAIN_VERSION = /^\d{1,4}\.\d{1,4}\.\d{1,4}$/
const NEWEST = `${DEFAULT_UPDATE_SOURCE}/latest/download`

const installerKey = async () => kitKeyOf(await loadPayload())
