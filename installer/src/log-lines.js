export const boxLogLines = (output) => output.split('\n')
  .map((line) => line.trim())
  .map((line) => isSafeWhole(line) || ASSERT.test(line) ? line : nameOnly(line))
  .filter((line, index, lines) => line && !(line.endsWith(' …') && line === lines[index - 1]))

export const scriptLines = (output) => output.split('\n')
  .map((line) => line.trim())
  .filter((line) => SCRIPT_LINE.test(line))

export const videoLibraryLines = (output) => output.split('\n')
  .map((line) => videoLibraryLine(line.trim()))
  .filter(Boolean)

export const cecLines = (output) => startLines(output).split('\n')
  .map((line) => line.trim())
  .filter((line) => line.startsWith('FREETVBOXD CEC '))

const withoutDeviceNames = (output) => output.replace(SENT_NAME, '$1…')
  .replace(CLAIMED_NAME, '$1…$2')

export const startLines = (output) => maskedLog(withoutDeviceNames(output))

export const maskedLog = (output) => maskedWhere({output, isPrivate: isUnsafe})

export const withoutPrivateLogLines = (text) => maskedWhere({output: text, isPrivate: showsTwoOrPrivate})

const maskedWhere = ({output, isPrivate}) => output.split('\n')
  .map((line) => isPrivate(line) ? nameOnly(line.trim()) || '…' : line).join('\n')

const isSafeWhole = (line) => WHOLE.test(line) && !isUnsafe(line) &&
  (!line.startsWith('FREETVBOXD PLAYER ') || PLAYER_FIELDS.test(line))

const isUnsafe = (line) => line.trim().indexOf(OUR_NAME) > 0 || showsTwoOrPrivate(line)

const showsTwoOrPrivate = (line) => line.includes(OUR_NAME) &&
  (line.indexOf(OUR_NAME) !== line.lastIndexOf(OUR_NAME) || PRIVATE_WORDS.test(line))

const OUR_NAME = 'FREETVBOXD '
const PRIVATE_WORDS = /:\/\/|\/recordings\/|HEARD=|TITLE=/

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
  'CRASH', 'PIP', 'OUTPUT (START|SET|KEPT|CONNECTED|WAKE|PIP|TRY|TIMEOUT|REVERT|LIMIT)',
  'INPUT (ODD_EVENT|RESULT|NOT_TRANSLATED|FETCH_KEYMAP|LAYOUT)', 'UI (LAYER|SCREEN|FRAMEBUFFERS?|PRESENT)',
  'PLAYER (DOLBY|SURROUND_SOUND|START|STALLED|RESCUE|RECORDING_TRACKS|TEMPO_ALLOWED|MOTION|' +
    'LIVE_[A-Z]+|RESTARTED_HERE|GROWING|WAITS_FOR_MORE|PLAYS_ON|STREAM_OPEN|SHIFT_OPEN|' +
    'SWITCH_BEGIN|SWITCH_END|PICTURE_SETTLED|SKIP|TEMPO_STUCK|FILE_READS|ENDED_BEFORE_IT_BEGAN|' +
    'STREAM_TICK .*RESTARTED=1)',
  'TIMESHIFT (WRITER_STOPPED|DISK_LOW|NO_DATA|READ_FAILED|WRITE_FAILED|SEGMENT_OPEN)',
].join('|') + ')([ =]|$)')
const FIELD_VALUE = '=(-?\\d+|[0-9a-f]+|[A-Za-z][\\w-]*|\\d+/[\\w-]*)'
const PLAYER_FIELDS = new RegExp(`^FREETVBOXD PLAYER [A-Z_]+(${FIELD_VALUE})?` +
  '( (ENDED|REFUSED|FEED_BEGINS|FEED_REFUSED|BACK|OFF|BEFORE|RESTART|SAVE_FAILED|NONE|FLUSH|' +
  'START_AGAIN|RETUNE|GIVE_UP|AC3_AND_EAC3_CHANNELS_CAN_BE_SILENT))*' +
  `( [A-Z][A-Z0-9_]*${FIELD_VALUE})*$`)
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
