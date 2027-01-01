import {randomBytes} from 'node:crypto'
import {redactSecrets} from './redact.js'
import {isMemoryWord, isStartWord} from './start-words.js'

export const readStartFacts = async (shell) => {
  const lines = []
  let stop = null
  for (const {title, command, linesOf} of START_READS) {
    const mark = `R${randomBytes(4).toString('hex')}`
    const reply = stop ? {error: stop} : await shell.run(limited({command, mark}), {timeoutMs: READ_MS})
      .catch((error) => ({error}))
    if (reply.error) stop = reply.error
    lines.push(...(reply.error ? [`${title}: could not be read (${reply.error.message})`]
      : linesOf(partsOf(linesWith({output: reply.output, mark})))))
  }
  return lines
}

const linesWith = ({output = '', mark}) => output.split('\n').map((line) => line.trim())
  .filter((line) => line.startsWith(`${mark} `)).map((line) => line.slice(mark.length + 1)).join('\n')

export const limited = ({command, mark, seconds = LIMIT_SECONDS}) => `( ( ${command} < /dev/null | ` +
  `while IFS= read -r line; do printf '%s %s\\n' ${mark} "$line"; done ) & pid=$!; ` +
  `tick="sleep 1"; left=${seconds}; ` +
  `usleep 1 2>/dev/null && tick="usleep 100000" && left=${seconds * 10}; ` +
  'while kill -0 $pid 2>/dev/null && [ $left -gt 0 ]; do $tick; left=$((left-1)); done; ' +
  'kill -9 $pid 2>/dev/null; true )'

const LIMIT_SECONDS = 12
const READ_MS = 30000
const BOOT_PROGRAM = '/dev/mmcblk0boot0'
const TREE = '/proc/device-tree'
const SCRIPTS = ['/home/hybroad/local.rc', '/etc/inittab', '/etc/init.d/rcS']
const USUAL_SCRIPTS = {'/home/hybroad/local.rc': '620c22f2d27fa9a53612d81781ec2318'}
const SCRIPT_TEXT = '/root|runlevel|eWindow|B_REFSW_BOXMODE'
const MAX_NAMES = 30
const MAX_LINES = 20
const MAX_SCRIPT_LINES = 20
const MAX_LINE = 240
const NOT_READ = 'could not be read'

const sectionsOf = (sections) => `{ ${sections.map(([name, command]) =>
  `echo "@@${name}"; ${command}`).join('; ')}; echo "@@done"; } 2>/dev/null`

const programCommand = sectionsOf([
  ['total', `strings ${BOOT_PROGRAM} | wc -l`],
  ['startup', `strings ${BOOT_PROGRAM} | grep -c STARTUP`],
  ['names', `strings ${BOOT_PROGRAM} | grep -E 'STARTUP|usbdisk|boot flash0' | ` +
    `grep -v 'rw runlevel=' | head -${MAX_NAMES}`],
])

const programLines = ({total, startup, names, done}) => {
  const read = Number(total?.[0])
  const found = Number(startup?.[0])
  const isKnown = done && read > 0 && /^\d+$/.test(startup?.[0] ?? '')
  const state = !isKnown ? NOT_READ
    : found > 0 ? `found (${countOf(found, 'line')})` : `not found in ${countOf(read, 'line')} of text`
  return [`STARTUP in the boot program: ${state}`,
    ...(names ?? []).map((line) => `Other text in the boot program: ${safe(line)}`)]
}

const memoryCommand = sectionsOf([
  ['meminfo', "grep -E '^(MemTotal|MemFree|Cma[A-Za-z]*|Vmalloc[A-Za-z]*):' /proc/meminfo"],
  ['driver', `cat /proc/bcmdriver/meminfo | head -${MAX_LINES}`],
  ['bootargs', `tr '\\000' '\\n' < ${TREE}/chosen/bootargs`],
  ['reg', `for file in ${TREE}/memory*/reg; do od -v -b $file | head -4; done`],
])

const memoryLines = ({meminfo, driver, bootargs, reg, done}) => {
  const words = (bootargs ?? []).join(' ').split(/\s+/).filter(Boolean)
  return [
    `Memory: ${meminfo?.length ? meminfo.map(evenly).map(safe).join(', ') : NOT_READ}`,
    ...(driver?.length ? driver.map((line) => `Memory of the driver: ${safe(evenly(line))}`)
      : [`Memory of the driver: ${NOT_READ}`]),
    `Memory words in the device tree: ${wordsIn({words, isWanted: isMemoryWord})}`,
    `Start words in the device tree: ${wordsIn({words, isWanted: isStartWord})}`,
    `Memory layout in the device tree: ${hexOf(reg) || NOT_READ}`,
    ...(done ? [] : ['Memory: the answer was cut off']),
  ]
}

const wordsIn = ({words, isWanted}) => words.length
  ? words.filter(isWanted).join(' ') || 'none' : NOT_READ

const kernelCommand = sectionsOf([
  ['version', 'uname -rv'],
  ['size', 'dmesg | wc -l'],
  ['first', "dmesg | grep -c 'Booting Linux'"],
  ['lines', "dmesg | grep -E 'cma: |brcm-cma |Memory: |vmalloc : |lowmem  : |bmem' | " +
    `grep -v 'ommand line' | head -${MAX_LINES}`],
])

const kernelLines = ({version, size, first, lines, done}) => {
  const isLogRead = done && Number(size?.[0]) > 0
  const hasStart = Number(first?.[0]) > 0
  const found = (lines ?? []).filter((line) => !/command line/i.test(line)).map(withoutTime)
  return [
    `Kernel: ${version?.[0] ? safe(version[0]) : NOT_READ}`,
    ...found.map((line) => `Kernel log: ${safe(line)}`),
    ...(!isLogRead ? [`Kernel log: ${NOT_READ}`]
      : !hasStart ? ['Kernel log: the first lines of the start are gone']
        : !found.length ? ['Kernel log: no memory lines at the start'] : []),
  ]
}

const scriptsCommand = sectionsOf(SCRIPTS.map((file) => [`file ${file}`,
  `if [ -e ${file} ]; then echo "sum $(md5sum < ${file} | cut -d' ' -f1)"; ` +
  `echo "count $(grep -cE '${SCRIPT_TEXT}' ${file})"; ` +
  `grep -nE '${SCRIPT_TEXT}' ${file} | head -${MAX_SCRIPT_LINES}; ` +
  `elif [ -d ${file.slice(0, file.lastIndexOf('/'))} ]; then echo missing; fi`]))

const scriptLines = ({done, ...parts}) => SCRIPTS.flatMap((file, index) => {
  const title = `Start script ${file}`
  const lines = parts[`file ${file}`] ?? []
  if (lines[0] === 'missing') return [`${title}: not on this box`]
  const sum = /^sum ([0-9a-f]{32})$/.exec(lines[0] ?? '')?.[1]
  const isWhole = done || parts[`file ${SCRIPTS[index + 1]}`]
  if (!sum || !isWhole) return [`${title}: ${NOT_READ}`]
  if (USUAL_SCRIPTS[file] === sum) return [`${title}: checksum ${sum}, the same as on 1.0.1832`]
  const count = Number(/^count (\d+)$/.exec(lines[1] ?? '')?.[1])
  const shown = lines.slice(2)
  return [`${title}: checksum ${sum}, ${countOf(count, 'line')} of interest`,
    ...shown.map((line) => `${title}, line ${safe(line)}`),
    ...(count > shown.length ? [`${title}: ${countOf(count - shown.length, 'more line')}`] : [])]
})

const START_READS = [
  {title: 'STARTUP in the boot program', command: programCommand, linesOf: programLines},
  {title: 'Memory', command: memoryCommand, linesOf: memoryLines},
  {title: 'Kernel', command: kernelCommand, linesOf: kernelLines},
  {title: 'Start scripts', command: scriptsCommand, linesOf: scriptLines},
]

export const startFactsCommands = () => START_READS.map(({command}) => command)

const partsOf = (output = '') => {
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

const hexOf = (lines = []) => lines.map((line) => line.split(/\s+/).slice(1)
  .filter((byte) => /^[0-7]{3}$/.test(byte))
  .map((byte) => parseInt(byte, 8).toString(16).padStart(2, '0')).join('')).join('')

const countOf = (count, word) => `${count} ${word}${count === 1 ? '' : 's'}`

const evenly = (line) => line.replace(/\s+/g, ' ')

const withoutTime = (line) => line.replace(/^\[\s*[\d.]+\]\s*/, '')

const safe = (line) => {
  const text = redactSecrets(line).replace(LONG_NUMBER, '********')
  return text.length > MAX_LINE ? `${text.slice(0, MAX_LINE - 1)}…` : text
}

const LONG_NUMBER = /(?<!0x[0-9a-f]*)\d{11,}/gi
