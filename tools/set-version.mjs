#!/usr/bin/env node
import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

export const DOWNLOAD_PAGES = []
export const VERSION_FILES = ['freetvboxd/freetvboxd.c', 'installer/package.json']
const RELEASE_VERSION = /^[1-9]\d*\.\d+\.\d+-mighty$/
const USAGE = 'Usage: node tools/set-version.mjs 1.0.17-mighty [repository folder]'

export const setVersion = async ({root, version}) => {
  if (typeof version !== 'string' || !RELEASE_VERSION.test(version)) {
    throw new Error(`${version} is not a MightyBox version such as 1.0.17-mighty.`)
  }
  if (version.length > 15) {
    throw new Error('The MightyBox device version must be at most 15 characters.')
  }
  const changes = await Promise.all(VERSION_FILES.map(async (file) => {
    const text = await fs.readFile(path.join(root, file), 'utf8')
    return {file, text: withVersion({file, text, version})}
  }))
  for (const {file, text} of changes) await fs.writeFile(path.join(root, file), text)
}

const withVersion = ({file, text, version}) => {
  const place = file.endsWith('.json')
    ? /^( {2}"version": ")[^"]*(",)$/m
    : /^(#define FREETVBOXD_VERSION ")[^"]*(")$/m
  if (!place.test(text)) throw new Error(`${file} has no version.`)
  return text.replace(place, (_, before, after) => `${before}${version}${after}`)
}

const main = async () => {
  const [version, folder] = process.argv.slice(2)
  if (!version) {
    console.error(USAGE)
    process.exitCode = 2
    return
  }
  const root = folder ?? path.dirname(path.dirname(fileURLToPath(import.meta.url)))
  await setVersion({root, version})
  console.log(`Set the version to ${version} in ${VERSION_FILES.join(', ')}.`)
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  main().catch((error) => {
    console.error(error.message)
    process.exitCode = 1
  })
}
