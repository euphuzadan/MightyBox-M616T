#!/usr/bin/env node
import crypto from 'node:crypto'
import {fileURLToPath} from 'node:url'

const SHELL_KEY_LINE = /^INSTALLER_KEY='[^']*'$/m
const POWERSHELL_MODULUS_LINE = /^(\s*)\$InstallerKeyModulus = '[^']*'$/m
const POWERSHELL_EXPONENT_LINE = /^(\s*)\$InstallerKeyExponent = '[^']*'$/m

export const signSums = ({sums, privateKeyPem}) =>
  crypto.sign('sha256', Buffer.from(sums), crypto.createPrivateKey(privateKeyPem))

export const verifySums = ({sums, signature, publicKey}) =>
  crypto.verify('sha256', Buffer.from(sums), publicKey, signature)

export const stampInstallerKey = ({shellScript, powerShellScript, publicKey}) => {
  const {spki, modulus, exponent} = keyForms(publicKey)
  return {
    shellScript: shellScript.replace(SHELL_KEY_LINE, `INSTALLER_KEY='${spki}'`),
    powerShellScript: powerShellScript
      .replace(POWERSHELL_MODULUS_LINE, `$1$InstallerKeyModulus = '${modulus}'`)
      .replace(POWERSHELL_EXPONENT_LINE, `$1$InstallerKeyExponent = '${exponent}'`),
  }
}

export const embeddedKeys = ({shellScript, powerShellScript}) => {
  const spki = shellScript.match(SHELL_KEY_LINE)?.[0].split("'")[1] || ''
  const modulus = powerShellScript.match(POWERSHELL_MODULUS_LINE)?.[0].split("'")[1] || ''
  const exponent = powerShellScript.match(POWERSHELL_EXPONENT_LINE)?.[0].split("'")[1] || ''
  return {spki, modulus, exponent}
}

export const scriptsHoldKey = ({shellScript, powerShellScript, publicKey}) => {
  const expected = keyForms(publicKey)
  const embedded = embeddedKeys({shellScript, powerShellScript})
  return embedded.spki === expected.spki && embedded.modulus === expected.modulus &&
    embedded.exponent === expected.exponent
}

const keyForms = (publicKey) => {
  const key = publicKey instanceof crypto.KeyObject ? publicKey : crypto.createPublicKey(publicKey)
  const {n, e} = key.export({format: 'jwk'})
  return {
    spki: key.export({format: 'der', type: 'spki'}).toString('base64'),
    modulus: Buffer.from(n, 'base64url').toString('base64'),
    exponent: Buffer.from(e, 'base64url').toString('base64'),
  }
}

// Keep the pure helpers available to fixture builders. This preview cannot issue releases.
if (process.argv[1] === fileURLToPath(import.meta.url)) {
  console.error('Installer signing is disabled for the MightyBox source preview.')
  process.exitCode = 1
}
