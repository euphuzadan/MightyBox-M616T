import {ENV_PARTITIONS} from './box.js'
import {readStartFacts} from './start-facts.js'
import {isMemoryWord, isStartWord} from './start-words.js'

const READ_MS = 30000

export const readBootFacts = async (shell) => {
  const {output, error} = await shell.run(bootFactsCommand(), {timeoutMs: READ_MS})
    .catch((reason) => ({error: reason}))
  if (error) return [`Not read: ${error.message}`]
  return [...bootFactLines(output), ...await readStartFacts(shell)]
}

export const NAMED = 'NAMED'
export const NOT_NAMED = 'NOT_NAMED'
export const NOT_READ = 'NOT_READ'

export const bootProgramNamesSetting = async (shell) => {
  const {output} = await shell.run(namesSettingCommand(), {timeoutMs: READ_MS}).catch(() => ({output: ''}))
  return [NAMED, NOT_NAMED].find((word) => output.split('\n').some((line) => line.trim() === word)) ?? NOT_READ
}

export const namesSettingCommand = () => `if strings ${BOOT_PROGRAM} 2>/dev/null | grep -qi memconfig; ` +
  `then echo ${NAMED}; elif [ "$(strings ${BOOT_PROGRAM} 2>/dev/null | wc -l)" -gt 0 ]; ` +
  `then echo ${NOT_NAMED}; fi`

export const bootFactsCommand = () => [
  ...ENV_PARTITIONS.map((partition, index) => `echo "@@copy${index + 1}"; strings ${partition} | ` +
    `grep -iE '^[a-z][a-z0-9_]*=|${MEMORY_TEXT}' | head -80`),
  'echo "@@cmdline"; cat /proc/cmdline',
  `echo "@@bolt"; strings ${BOOT_PROGRAM} | grep -iE '${MEMORY_TEXT}|rw runlevel=' | head -20`,
  `echo "@@boltsum"; md5sum ${BOOT_PROGRAM} | cut -d' ' -f1`,
  ...['board', 'date', 'tag'].map((name) =>
    `echo "@@${name}"; tr -d '\\000' < ${BOLT_TREE}/${name}; echo`),
  ...['board-id', 'product-id'].map((name) => `echo "@@${name}"; od -b ${BOLT_TREE}/${name}`),
  'echo "@@factory"; cat /etc/version',
  'echo "@@kernel"; uname -r',
].map((command) => `{ ${command}; } 2>/dev/null`).join('; ')

export const bootFactLines = (output) => {
  const parts = partsOf(output)
  const [first = ''] = parts.factory ?? []
  return [
    ...ENV_PARTITIONS.flatMap((_, index) =>
      copyLines({number: index + 1, lines: parts[`copy${index + 1}`]})),
    `Memory words of the running start: ${wordsOf({parts, isWanted: isMemoryWord}) || 'none'}`,
    `Other words of the running start: ${wordsOf({parts, isWanted: isStartWord}) || 'none'}`,
    ...(parts.bolt ?? []).map((line) => `Text in the BOLT program: ${shortened(line)}`),
    `BOLT program: checksum ${only(parts.boltsum)}, built ${only(parts.date)}, tag ${only(parts.tag)}`,
    `Board: ${only(parts.board)}, board id ${hexOf(parts['board-id'])}, ` +
      `product id ${hexOf(parts['product-id'])}`,
    `Factory software: ${first || 'unknown'}, kernel ${only(parts.kernel)}`,
  ]
}

export const withHiddenValues = (settings) => Object.fromEntries(Object.entries(settings)
  .map(([name, value]) => [name, SHOWN_NAME.test(name) ? value : HIDDEN]))

const HIDDEN = '(value hidden)'
const BOOT_PROGRAM = '/dev/mmcblk0boot0'
const BOLT_TREE = '/proc/device-tree/bolt'
const MEMORY_TEXT = 'memconfig|vmalloc=|bmem='
const SETTING = /^([a-z][a-z0-9_]*)=(.*)$/i
const SHOWN_NAME = new RegExp('^(MEMCONFIG|RUNLEVEL|STARTUP|KERNEL|ROOTFS|BAKKERNEL|BAKROOTFS|' +
  'BOOTOK|BOOTTIME|WIFI_VENDOR|BFW_UPDATE_STATUS|FACTORYTESTVERSION|BOLT_VERSION|' +
  'BOLT_HYBROAD_VERSION|(KERNEL|ROOTFS)[01]VERSION|ROOT[01]FSTYPE)$', 'i')
const MAX_LINE = 240

const partsOf = (output) => {
  const parts = {}
  let name = null
  for (const line of output.split('\n').map((text) => text.trim())) {
    if (line.startsWith('@@')) {
      name = line.slice(2)
      parts[name] = []
    } else if (name && line) parts[name].push(line)
  }
  return parts
}

const copyLines = ({number, lines = []}) => {
  const settings = lines.map((line) => SETTING.exec(line)).filter(Boolean)
  const hasMemory = settings.some(([, name]) => name === 'MEMCONFIG')
  const loose = lines.filter((line) => !SETTING.test(line))
  const title = `Boot settings, copy ${number}`
  return [
    lines.length ? `${title}: MEMCONFIG is ${hasMemory ? 'there' : 'missing'}`
      : `${title}: nothing could be read`,
    ...settings.map(([, name, value]) =>
      `${title}: ${shortened(`${name}=${SHOWN_NAME.test(name) ? value : HIDDEN}`)}`),
    ...loose.map((line) => `${title}, loose text: ${shortened(line.slice(line.search(LOOSE_MEMORY)))}`),
  ]
}

const LOOSE_MEMORY = new RegExp(MEMORY_TEXT, 'i')

const wordsOf = ({parts, isWanted}) => (parts.cmdline ?? []).join(' ').split(/\s+/)
  .filter(isWanted).join(' ')

const hexOf = (lines = []) => {
  const bytes = (lines[0] ?? '').split(/\s+/).slice(1)
  return bytes.map((byte) => parseInt(byte, 8).toString(16).padStart(2, '0')).join('') || 'unknown'
}

const only = (lines = []) => lines[0] ?? 'unknown'

const shortened = (text) => text.length > MAX_LINE ? `${text.slice(0, MAX_LINE - 1)}…` : text
