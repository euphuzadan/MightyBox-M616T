import fs from 'node:fs/promises'
import path from 'node:path'
import {bootFactLines, bootFactsCommand} from './boot-facts.js'
import {DATA_DIR, INSTALL_DIR} from './box.js'
import {boxLogLines, cecLines, scriptLines, videoLibraryLines} from './log-lines.js'
import {redactSecrets} from './redact.js'
import {STATE_ROOT} from './state.js'

export const REPORT_DIRECTORY = path.join(STATE_ROOT, 'reports')

export const makeFailureReport = async ({shell, fingerprint, failedPart, reason, parts = [],
  ssh = null}) =>
  redactSecrets({
    made: new Date().toISOString(),
    failedPart,
    reason,
    parts,
    ...(ssh && {ssh}),
    ...fingerprint,
    box: shell ? await readBoxDetails(shell) : 'The box could not be reached.',
  })

export const saveFailureReport = async ({report, directory = REPORT_DIRECTORY}) => {
  const version = String(report.identity?.factoryVersion ?? 'unknown').replace(/[^\w.]/g, '')
  const time = report.made.slice(0, 19).replace(/\D/g, '')
  await fs.mkdir(directory, {recursive: true, mode: 0o700})
  const file = path.join(directory, `freetvbox-report-${version}-${time}.json`)
  await fs.writeFile(file, `${JSON.stringify(report, null, 2)}\n`, {mode: 0o600})
  return file
}

export const readBoxDetails = async (shell) => {
  const details = {}
  for (const [name, {command, lines = linesOf}] of Object.entries(DETAILS)) {
    details[name] = await shell.run(command, {timeoutMs: DETAIL_MS})
      .then(({output}) => lines(output), (error) => [`Not read: ${error.message}`])
  }
  return details
}

const DETAIL_MS = 30000
const LOG = `${DATA_DIR}/freetvboxd.log`
const LOGS_OLDEST_FIRST = ['freetvboxd.older.log', 'freetvboxd.previous.log', 'freetvboxd.log']
  .map((name) => `${DATA_DIR}/${name}`).join(' ')
const TUNER_CONFIG = '/home/hybroad/share/.DTV_frontend_config.cfg'
const FOUND_LINES = 'MAKER_|FEATURE_OFF|START_SETTING|BOARD_INIT|PLATFORM_INIT|PLAYER_START|' +
  'DISPLAY_START|MAKER_START|FRONTEND_INIT|TUNER|TUNE_|VSYNC|FRAMEBUFFERS|DOLBY|SURROUND_SOUND|INPUT |CRASH '

const MAKER_SIZES = `grep -haE '^FREETVBOXD MAKER_SIZE ' ${LOGS_OLDEST_FIRST} 2>/dev/null`
const LIBRARY_ERRORS = `grep -haE '^(### Error at |\\[/decoder\\.c:[0-9]+\\](Error|Warning):)' ` +
  `${LOGS_OLDEST_FIRST} 2>/dev/null`
const LAST_OF_EACH_COUNT = `awk '{ kind = $0; sub(/ [0-9]+$/, "", kind); ` +
  'if (kind in at) delete line[at[kind]]; at[kind] = NR; line[NR] = $0 } ' +
  `END { for (n = 1; n <= NR; n++) if (n in line) print line[n] }'`

const BUTTON_PRESS = 'FREETVBOXD KEY CODE=(digit|[0-9a-f]+ RAW=1[0e][0-9a-f]{6}) KIND=[0-9] '

export const remoteCommand = () => `echo "Button presses: $(grep -acE '${BUTTON_PRESS}' ${LOG} ` +
  `2>/dev/null)"; grep -a 'FREETVBOXD INPUT ' ${LOG} 2>/dev/null | head -20`

const DETAILS = {
  libraries: {command: 'md5sum /home/hybroad/lib/*.so* /home/hybroad/lib/*.ko 2>/dev/null'},
  versions: {command: 'cat /etc/version; uname -r; strings -n 6 /home/hybroad/lib/libzebra.so | ' +
    "grep -m3 -E '^[0-9]+[.][0-9]+[.][0-9]{3,5}$'"},
  bootSettings: {command: bootFactsCommand(), lines: bootFactLines},
  drive: {command: "grep ' sd' /proc/partitions; readlink /sys/block/sda; grep '^/dev/sd' /proc/mounts"},
  tunerSettings: {command: `readlink ${TUNER_CONFIG}; grep -E ` +
    `'^(tunerName|tunerTag|I2Cport|inputBand|parserBand|DemodulatorAdd|TunerAdd)=' ${TUNER_CONFIG}`},
  found: {command: `grep -aE '${FOUND_LINES}' ${LOG} 2>/dev/null | sort -u | head -300`,
    lines: (output) => boxLogLines(output).filter((line) => !line.endsWith(' …'))},
  remote: {command: remoteCommand()},
  keymaps: {command: 'ls /home/hybroad/share/keymap 2>/dev/null'},
  lastLines: {command: `tail -n 1500 ${LOG} 2>/dev/null`,
    lines: (output) => boxLogLines(output).slice(-150)},
  lastCecLines: {command: `grep -a '^FREETVBOXD CEC ' ${LOG} 2>/dev/null | tail -60`, lines: cecLines},
  lastPictureInPictureLines: {command: `{ ${MAKER_SIZES} | sort -u; ` +
    `grep -haE '^FREETVBOXD (PIP|OUTPUT (START|SET)) ' ${LOGS_OLDEST_FIRST} 2>/dev/null | ` +
    "grep -v '^FREETVBOXD PIP STEP ' | tail -80; }",
    lines: boxLogLines},
  videoLibraryErrorLines: {command: `${LIBRARY_ERRORS} | ${LAST_OF_EACH_COUNT} | tail -20`,
    lines: videoLibraryLines},
  earlierLines: {command: `tail -n 600 ${DATA_DIR}/freetvboxd.previous.log 2>/dev/null`,
    lines: (output) => boxLogLines(output).slice(-60)},
  olderLines: {command: `tail -n 600 ${DATA_DIR}/freetvboxd.older.log 2>/dev/null`,
    lines: (output) => boxLogLines(output).slice(-60)},
  bootLog: {command: `tail -n 60 ${INSTALL_DIR}/boot.log 2>/dev/null`, lines: scriptLines},
  watchdogLog: {command: `tail -n 40 ${DATA_DIR}/watchdog.log 2>/dev/null`, lines: scriptLines},
}

const linesOf = (output) => output.split('\n').map((line) => line.trimEnd()).filter(Boolean)
