export const boxLogLines = (output) => output.split('\n')
  .map((line) => line.trim())
  .map((line) => WHOLE.test(line) || ASSERT.test(line) ? line : nameOnly(line))
  .filter((line, index, lines) => line && !(line.endsWith(' …') && line === lines[index - 1]))

export const scriptLines = (output) => output.split('\n')
  .map((line) => line.trim())
  .filter((line) => SCRIPT_LINE.test(line))

export const videoLibraryLines = (output) => output.split('\n')
  .map((line) => videoLibraryLine(line.trim()))
  .filter(Boolean)

export const cecLines = (output) => withoutDeviceNames(output).split('\n')
  .map((line) => line.trim())
  .filter((line) => line.startsWith('FREETVBOXD CEC '))

export const withoutDeviceNames = (output) => output.replace(SENT_NAME, '$1…')
  .replace(CLAIMED_NAME, '$1…$2')

const videoLibraryLine = (line) => {
  if (LIBRARY_ERROR.test(line)) return line
  const [, start, words] = DECODER.exec(line) ?? []
  if (!start) return ''
  return DECODER_COUNT.test(words) ? line : `${start} …`
}

export const processLines = (output) => output.split('\n').map(processLine)

const processLine = (line) => {
  const [, start, words] = PROCESS.exec(line) ?? []
  if (!start) return /^UID /.test(line) ? line : line && '…'
  const [program, ...rest] = words.split(' ')
  return rest.length && !KNOWN_WORDS.test(words) ? `${start}${program} …` : `${start}${words}`
}

const SENT_NAME = /(OPCODE=47 OPERANDS=)[0-9a-f ]+/g
const CLAIMED_NAME = /(CEC CLAIM NAME=).*( TYPE=)/g
const PROCESS = /^(\S+\s+\d+\s+\d+\s+\d+\s+\S+\s+\S+\s+[\d:-]+\s+)(\S.*?)\s*$/
const KNOWN_WORDS = new RegExp('^(sh /(tmp/sda1|root)/freetvbox/[\\w.-]+\\.sh|/usr/sbin/dropbear|' +
  'telnetd|bsa_server|sleep)( |$)')

const WHOLE = new RegExp('^FREETVBOXD (' + [
  'MAKER_[A-Z_]+', 'FEATURE_OFF', 'START_SETTING', 'BOARD_INIT', 'PLATFORM_INIT', 'PLAYER_START',
  'DISPLAY_START', 'FRONTEND_INIT', 'TUNER', 'TUNER_LAYOUT', 'TUNER_WORDS', 'TUNER_WAKE',
  'TUNE_FAILED', 'TUNE_REFUSED', 'PARSER_BAND', 'PARSER_ERROR', 'RECPUMP_[A-Z_]+', 'STALL',
  'CALLBACK', 'VSYNC', 'EXIT', 'BOOT_CAUSE', 'CHIP_WATCHDOG', 'LVGL_ASSERT',
  'CRASH', 'PIP', 'OUTPUT (START|SET)',
  'INPUT (ODD_EVENT|RESULT|NOT_TRANSLATED|FETCH_KEYMAP|LAYOUT)', 'UI (LAYER|SCREEN|FRAMEBUFFERS?|PRESENT)',
  'PLAYER (DOLBY|SURROUND_SOUND|START|STALLED|RESCUE|RECORDING_TRACKS|TEMPO_ALLOWED|MOTION|' +
    'LIVE_[A-Z]+|RESTARTED_HERE)',
].join('|') + ')([ =]|$)')
const ASSERT = /^!!! Assert at [\w./-]+:\d+$/
const LIBRARY_ERROR = /^### Error at [\w./-]+\.c:\d+$/
const DECODER = /^(\[\/decoder\.c:\d+\](?:Error|Warning):)(.*)$/
const DECODER_COUNT = new RegExp('^(Audio decoder pts error, error count|Audio decoder underflow, num is|' +
  'Main video decoder (pts )?error, error count|Main video decoder fifo underflow, underflow num) \\d+$')
const SCRIPT_LINE = new RegExp('^(BOOT_HOOK|STAGE|DISK|PENDING|STOP:|STARTED|ALPINE|TELNET|' +
  'DHCP|SSH|UNINSTALL|DISK_SCREEN|\\d{4}-\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d WATCHDOG)( |:|$)')

const nameOnly = (line) => {
  const name = /^FREETVBOXD ([A-Z_]+)([ =]|$)/.exec(line)?.[1]
  return name ? `FREETVBOXD ${name} …` : ''
}
