import {readFileSync, readdirSync} from 'node:fs'
import {join} from 'node:path'

const dataFolder = '/tmp/sda1/freetvbox/'
const tableFile = 'freetvboxd/reset_settings.c'
const sourceFolders = ['freetvboxd', 'web-app', 'ui']
const scriptFolders = ['freetvboxd', 'boot-hook', 'alpine']
const filesOutsideTheDataFolder = {
  'ap6105_usb.hcd': 'Fetch firmware',
  'audio-status': 'in memory, /tmp/freetvbox-bt',
  'pad-status': 'in memory, /tmp/freetvbox-bt',
  'welcome.ts': 'in the Alpine folder',
  'video.tag': 'in the Alpine folder'
}
const filesInClassedFolders = {
  '.kept-restore/': ['ready'],
  'agents/': ['access', 'keys'],
  'bluetooth/': ['game-pad-2.bond', 'game-pad.bond', 'game-pads-swapped', 'headphones-spike',
    'key-log', 'local-keys', 'pad-reports.raw', 'pad-spike', 'remote.bond', 'remote.gatt', 'voice-capture', 'voice.raw'],
  'imagery/': ['box-channels.cache'],
  'ssh/': ['computers', 'developer_keys', 'developer_mode', 'maintenance_keys'],
  'web/': ['last-backup', 'media-key.txt', 'tokens.txt']
}
const privateFiles = {'voice-use.txt': ['freetvboxd/display.c', 'freetvboxd/reset_settings.c']}
const placesThatSendFiles = ['freetvboxd', 'web-app', 'installer/src', 'scripts', 'boot-hook']
const scriptOnlyNames = [
  'display-probe', 'display-probe.once', 'fetch-relink-hold',
  'kept-settings.txt', 'live-probe', 'live-probe.once', 'phone-web.enabled', 'start-bridge.sh',
  'start-core.sh'
]

const main = () => {
  const table = readTable()
  const listed = process.argv[2]
    ? readFileSync(process.argv[2], 'utf8').split('\n').filter(Boolean)
    : []
  const missing = [
    ...pathsInSources().filter(({path}) => !classOf(table, path)),
    ...namesInSources().filter(({path}) => !nameIsKnown(table, path)),
    ...pathsInScripts().filter(({path}) => !classOf(table, path)),
    ...listed.filter((path) => !classOf(table, path)).map((path) => ({path, where: 'the listing'}))
  ]
  const misplaced = remoteButtonKeysInSettings()
  missing.forEach(({path, where}) => console.log(`FAIL reset files: ${path} (${where}) has no ` +
    `class. Add it to files[] in ${tableFile}: RESET_CLEARED if Reset settings clears it, ` +
    'RESET_KEPT if not'))
  misplaced.forEach((key) => console.log(`FAIL reset files: settings.conf holds "${key}". Reset ` +
    'settings clears settings.conf but keeps the Remote buttons choices: save them in ' +
    'the remote-buttons file'))
  const leaks = privateFileLeaks()
  leaks.forEach(({name, file}) => console.log(`FAIL reset files: ${file} names ${name}. That ` +
    'file stays on the box: it goes into no backup, no report and no answer'))
  if (table.size < 60) console.log(`FAIL reset files: read only ${table.size} rows`)
  if (missing.length || misplaced.length || leaks.length || table.size < 60) process.exit(1)
  console.log(`reset files: ${table.size} files and folders classed`)
}

const privateFileLeaks = () =>
  Object.entries(privateFiles).flatMap(([name, allowed]) =>
    readFolders(placesThatSendFiles, /\.(c|h|js|mjs|sh)$/)
      .filter(({file, text}) => text.includes(name) && !allowed.includes(file))
      .map(({file}) => ({name, file})))

const readTable = () => {
  const source = readFileSync(tableFile, 'utf8')
  const pending = readFileSync('freetvboxd/reset_settings.h', 'utf8')
    .match(/RESET_PENDING_FILE "([^"]+)"/)[1]
  const rows = source.matchAll(/^ {2}\{(?:"([^"]+)"|RESET_PENDING_FILE), (RESET_\w+)\},$/gm)
  return new Map([...rows].map(([, path, kind]) => [path ?? pending, kind]))
}

const classOf = (table, path) => {
  const name = withoutEnding(path)
  if (table.has(path)) return table.get(path)
  if (table.has(name)) return table.get(name)
  if (table.has(`${name}/`)) return table.get(`${name}/`)
  const folder = [...table.keys()]
    .filter((key) => key.endsWith('/') && name.startsWith(key))
    .sort((a, b) => b.length - a.length)[0]
  if (folder) return table.get(folder)
  return /\.log$/.test(name) || scriptOnlyNames.includes(name) ? 'RESET_KEPT' : undefined
}

const withoutEnding = (path) =>
  path.replace(/\/$/, '').replace(/\.new$/, '').replace(/(?<=[a-z])\.previous$/, '')

const nameIsKnown = (table, name) =>
  classOf(table, name) ||
  [...table.keys()].some((path) => path.endsWith(`/${name}`)) ||
  name in filesOutsideTheDataFolder ||
  Object.values(filesInClassedFolders).some((names) => names.includes(name))

const pathsInSources = () => {
  const defines = readDefines()
  const literals = sources().flatMap(({file, text}) =>
    [...text.matchAll(/"(\/tmp\/sda1\/freetvbox\/[^"%]+)"/g)]
      .map(([, path]) => ({path, where: file})))
  const expanded = [...defines]
    .map(([name, {value, file}]) => ({path: expand(defines, value), where: `${file} ${name}`}))
    .filter(({path}) => path?.startsWith(dataFolder))
  return [...literals, ...expanded]
    .map(({path, where}) => ({path: path.slice(dataFolder.length), where}))
    .filter(({path}) => path)
}

const namesInSources = () =>
  [...readDefines()]
    .filter(([name, {value}]) => /_FILE(_NAME)?$|_NAME_FILE$/.test(name) && /^"[^"/%]+"$/.test(value))
    .map(([name, {value, file}]) => ({path: value.slice(1, -1), where: `${file} ${name}`}))

const pathsInScripts = () =>
  readFolders(scriptFolders, /\.sh$/).flatMap(({file, text}) => {
    const direct = text.matchAll(/(?:\/tmp\/sda1\/freetvbox|\$base|\$data)\/([\w.-]+)/g)
    return [...direct].map(([, path]) => ({path, where: file}))
  })

const remoteButtonKeysInSettings = () =>
  [...readFileSync('freetvboxd/settings.c', 'utf8').matchAll(/_KEY "([^"]*button[^"]*)"/g)]
    .map(([, key]) => key)

const readDefines = () => {
  const defines = new Map()
  sources().forEach(({file, text}) => {
    const lines = text.replaceAll('\\\n', ' ').matchAll(/^#define (\w+) +(\S.*)$/gm)
    for (const [, name, value] of lines) {
      const key = defines.has(name) ? `${name}@${file}` : name
      defines.set(key, {value: value.trim(), file})
    }
  })
  return defines
}

const expand = (defines, value, depth = 0) => {
  const parts = value.match(/"[^"]*"|\w+/g) ?? []
  if (depth > 6 || parts.join('') !== value.replaceAll(' ', '')) return undefined
  const texts = parts.map((part) => part.startsWith('"')
    ? part.slice(1, -1)
    : defines.has(part) ? expand(defines, defines.get(part).value, depth + 1) : undefined)
  return texts.includes(undefined) ? undefined : texts.join('')
}

const sources = () => readFolders(sourceFolders, /\.[ch]$/)

const readFolders = (folders, pattern) => folders.flatMap((folder) =>
  readdirSync(folder).filter((name) => pattern.test(name)).sort().map((name) => {
    const file = join(folder, name)
    return {file, text: readFileSync(file, 'utf8')}
  }))

main()
