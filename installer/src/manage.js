import fs from 'node:fs/promises'
import path from 'node:path'
import * as box from './box.js'
import {connectToBox, checkBox, prepareDrive, requireInstallable, restartInstalledBox}
  from './install.js'
import {loadBoxState, knownBoxes, boxDirectory} from './state.js'
import {freetvboxdStatus} from './discover.js'
import {snapshotFetchData, planFetchImport, showFetchPlan, applyFetchImport}
  from './fetch-import.js'
import {deleteKeptSets, listKeptSets} from './kept.js'
import {clearFetchFiles, parseRecordingSpace, recordingSpaceCommand} from './clear-fetch.js'
import {PVR_DIR, RECORDINGS_DIR_ON_HOST} from './fetch-recordings.js'
import {laterSources} from './install-choices.js'
import {missingLines} from './not-restored.js'
import {bringAcross} from './bring-across.js'
import {SOME_UNREAD} from './source-choice.js'
import {askOnce} from './http-reply.js'
import {ADMIN_USERNAME, createClient} from './tvheadend.js'
import {redactSecrets} from './redact.js'
import {boxAdminLogin} from './admin-login.js'
import {showLoginReport} from './login-report.js'
import {loadPayload, compatFiles} from './payload.js'
import {assessCompatibility, checkLibrariesOnBox, readIdentity, FINGERPRINT_FILE}
  from './compat-check.js'
import {buildFingerprint} from './compat.js'
import {withHiddenValues} from './boot-facts.js'
import {readBoxDetails} from './failure-report.js'
import {readSignalReport} from './signal-report.js'
import {runLibraryCheck} from './library-check.js'
import {requireSameBox} from './same-box.js'
import {installedVersionCommand, versionIn} from './silent-box.js'
import {processLines, startLines} from './log-lines.js'
import {READABLE, withReportDrive} from './report-drive.js'
import {offersWayBack} from './fetch-return.js'
import {readLibraryFacts, withLibraryFacts} from './library-facts.js'
import {HOOK_PATH} from './memconfig.js'
import {isEraseAgreed} from './drive-words.js'
import {withAdvice} from './ui.js'

export const status = async ({host}) => {
  const freetvboxd = await freetvboxdStatus({host})
  const tvheadend = await askOnce(`http://${host}:9981/api/serverinfo`,
    {signal: AbortSignal.timeout(5000)}).then((r) => r.status).catch(() => null)
  const state = freetvboxd?.mac ? await loadBoxState(freetvboxd.mac) : null
  return {
    host,
    freetvboxd: freetvboxd
      ? {version: freetvboxd.version, mac: freetvboxd.mac, tuners: freetvboxd.tuners}
      : null,
    tvheadend: tvheadend === null ? 'not answering' : tvheadend === 401 ? 'running (login needed)'
      : `running (HTTP ${tvheadend})`,
    knownToThisComputer: Boolean(state),
  }
}

export const doctor = async ({host, mac = null, connect = connectToBox, now = Date.now,
  readPayload = loadPayload}) => {
  const shell = await connect({host})
  try {
    const report = await readReport({host, mac, shell: withinTime({shell, now}), rawShell: shell})
    const {error} = await shell.run('true', {timeoutMs: LAST_CHECK_MS})
    if (error) throw lostBox(error)
    if (!report.box.cmdline.includes(HOOK_PATH)) {
      report.libraryFacts = await readLibraryFacts({shell, limitMs: LIBRARY_MS,
        compat: compatFiles(await readPayload().catch(() => null))})
    }
    return redactSecrets(report)
  } finally {
    shell.close?.()
  }
}

const REPORT_MS = 150000
const PART_MS = 30000
const LAST_CHECK_MS = 15000
const LIBRARY_MS = 60000

export const isShortReport = ({drive, storage}) => !READABLE.includes(drive) ||
  typeof storage === 'string'

const readReport = async ({host, mac, shell, rawShell}) => {
  const described = await box.describeBox(shell)
  requireSameBox({expected: mac, mac: described.mac})
  return withReportDrive({shell, close: rawShell, work: (drive) =>
    readParts({host, described, ...drive})})
}

const readParts = async ({host, described, drive, shell}) => {
  const report = {host, collected: new Date().toISOString(), box: described, drive}
  const read = (command) => shell.run(command).then(({output}) => output, notRead)
  report.freetvbox = versionIn(await read(installedVersionCommand)) ?? 'unknown'
  report.fingerprint = await box.fingerprint(shell)
  report.environment = withHiddenValues((await box.readEnvironment(shell)).values)
  report.storage = await box.checkStorage(shell, {canMount: false}).catch(notRead)
  report.recordingSpace = parseRecordingSpace(await read(recordingSpaceCommand(
    {fetchFolder: PVR_DIR, ownFolder: RECORDINGS_DIR_ON_HOST,
      otherFolders: ['hyhlshare', 'PVOD'].map((name) => `${box.MOUNT_POINT}/${name}`)})))
  for (const name of ['boot.log', 'boot.previous.log', 'dhcp.log']) {
    report[name] = await read(`tail -40 ${box.INSTALL_DIR}/${name} 2>/dev/null`)
  }
  report.details = await readBoxDetails(shell)
  report.channels = await readSignalReport({shell})
  report.starts = await startLogs({read})
  report.updateLog = await read(`tail -60 ${box.INSTALL_DIR}/update.log 2>/dev/null`)
  report.wifiLog = await read(`tail -40 ${box.DATA_DIR}/wifi.log 2>/dev/null`)
  report.processes = processLines(await read('ps -ef | grep -vE "\\[|ps -ef"')).join('\n')
  return report
}

const notRead = (error) => `Not read: ${error.message}`

const withinTime = ({shell, now}) => {
  const latest = now() + REPORT_MS
  return Object.assign(Object.create(shell), {run: async (command, {timeoutMs = PART_MS} = {}) => {
    const left = latest - now()
    if (left <= 0) throw new Error('The box took too long to answer.')
    const reply = await shell.run(command, {timeoutMs: Math.min(timeoutMs, PART_MS, left)})
    if (reply.error) throw lostBox(reply.error)
    return reply
  }})
}

const lostBox = (cause) =>
  Object.assign(new Error('The box stopped answering.'), {code: 'connect', cause})

const START_LOGS = ['freetvboxd.log', 'freetvboxd.previous.log', 'freetvboxd.older.log']
const START_LINES = 'FREETVBOXD (BOARD_INIT|PLAYER_START|DISPLAY_START|FRONTEND_INIT|TUNER|READY|VSYNC|OUTPUT|' +
  'CEC|STANDBY|POWER|UPDATE|HEALTH|WATCHDOG|RESTART|CRASH|UI (LAYER|SCREEN|FRAMEBUFFER|SAVED_LISTS))'

const startLogs = async ({read}) => {
  const starts = {}
  for (const name of START_LOGS) {
    const output = await read(`grep -aE '${START_LINES}' ${box.DATA_DIR}/${name} 2>/dev/null | head -120`)
    if (output) starts[name] = startLines(output)
  }
  return starts
}

export const SETTINGS_LOCK_OFF_COMMAND = `/sbin/chroot ${box.DATA_DIR}/alpine /usr/bin/curl -fsS ` +
  '--max-time 10 -X POST http://127.0.0.1:9990/settings-lock/off'

export const turnOffSettingsLock = async ({shell}) => {
  const {output} = await shell.run(SETTINGS_LOCK_OFF_COMMAND)
  if (/"on":false/.test(output)) return
  throw withAdvice(new Error('The Settings lock is still on.'),
    'Check that the TV shows the Freetvbox menu, then run "freetvbox reset-pin" again.')
}

export const resetPin = async ({host, ui}) => {
  const shell = await ui.step(`Connect to the box at ${host}`, () => connectToBox({host}))
  try {
    await ui.step('Turn the Settings lock off', () => turnOffSettingsLock({shell}))
  } finally {
    shell.close?.()
  }
}

export const check = async ({host, ui, options = {}, onReadingDrive}) => {
  const shell = await connectToBox({host})
  try {
    const compat = compatFiles(await loadPayload().catch(() => null))
    const facts = await withLibraryFacts({shell, ui, compat,
      work: () => checkBox({shell, onReadingDrive})})
    const assessment = await assessCompatibility({shell, facts, ui, compat,
      options: {...options, checkLibraries: true}})
    return {...facts, assessment, canGoBackToFetch: await offersWayBack({shell, found: facts})}
  } finally {
    shell.close?.()
  }
}

export const setUpDriveInBox = async ({host, mac = null, drive, typed = null, ui,
  connect = connectToBox, look = checkBox, readPayload = loadPayload}) => {
  if (drive?.state === 'used' && !isEraseAgreed({drive, typed})) {
    throw withAdvice(new Error('The word to erase the hard drive wasn\'t typed.'),
      'Search for the box again and choose it.')
  }
  const shell = await ui.step(`Connect to the box at ${host}`, () => connect({host, ui}))
  try {
    const facts = await ui.step('Check the box', () => look({shell}))
    requireSameBox({expected: mac, mac: facts.mac})
    requireInstallable(await assessCompatibility({shell, facts, ui,
      compat: compatFiles(await readPayload().catch(() => null))}))
    if (!facts.storage.drive) return {freeGb: facts.storage.freeGb}
    const isSame = ['model', 'sectors', 'state', 'print'].every((key) => facts.storage.drive[key] === drive?.[key])
    if (!isSame) {
      throw withAdvice(new Error('The hard drive isn\'t the same as before.'),
        'Search for the box again and check the drive on the screen.')
    }
    await prepareDrive({shell, ui, facts, agree: async () => true})
    return {freeGb: facts.storage.freeGb}
  } finally {
    shell.close?.()
  }
}

export const collectFingerprint = async ({host, ui}) => {
  const shell = await ui.step(`Connect to the box at ${host}`, () => connectToBox({host}))
  try {
    const described = await box.describeBox(shell)
    const {hashes} = await box.fingerprint(shell)
    const environment = (await box.readEnvironment(shell)).values
    const identity = await readIdentity({shell, environment, tuners: described.tuners})
    const {required, built, libraryCheck} = compatFiles(await loadPayload().catch(() => null))
    const symbols = required
      ? await ui.step('Check the box libraries', () => checkLibrariesOnBox({shell, required}))
      : null
    const library = await ui.step('Check the box libraries keep their settings in place',
      () => runLibraryCheck({shell, program: libraryCheck}))
    const details = await readBoxDetails(shell)
    return redactSecrets({...buildFingerprint({identity, hashes, symbols, library,
      installerBuilt: built}), box: details})
  } finally {
    shell.close?.()
  }
}

export const savedFingerprints = async () => {
  const boxes = await knownBoxes()
  const found = await Promise.all(boxes.map(async (state) => {
    const file = path.join(boxDirectory(state.mac), FINGERPRINT_FILE)
    const text = await fs.readFile(file, 'utf8').catch(() => null)
    return text ? {file, fingerprint: JSON.parse(text)} : null
  }))
  return found.filter(Boolean)
}

const onOwnBox = async ({host, mac: expected = null, ui, connect = connectToBox}, work) => {
  const shell = await ui.step(`Connect to the box at ${host}`, () => connect({host, ui}))
  try {
    const {mac} = await box.describeBox(shell)
    requireSameBox({expected, mac})
    return await work({shell, mac})
  } catch (error) {
    await showLoginReport({error, shell, ui})
    throw error
  } finally {
    shell.close?.()
  }
}

export const deleteKeptOnBox = ({ids, ...access}) => onOwnBox(access, ({shell, mac}) =>
  deleteKeptSets({shell, ui: access.ui, mac, ids}))

export const clearFetchOnBox = ({typed, dryRun, ...access}) => onOwnBox(access, ({shell}) =>
  clearFetchFiles({shell, ui: access.ui, typed, dryRun}))

export const laterSourcesOnBox = (access) => onOwnBox(access, async ({shell, mac}) => {
  const {host, ui} = access
  const client = await signedInClient({shell, mac, host, ui})
  const sources = await ui.step('Read the recordings and settings on the hard drive', async () =>
    laterSources({sets: await listKeptSets({shell, mac}), plan: await planFetchImport({shell, client})}))
  return {mac, sources}
})

export const bringInOnBox = async ({chosen, bring = bringAcross, restart = restartInstalledBox,
  ...access}) => {
  const {host, ui} = access
  return onOwnBox(access, async ({shell, mac}) => {
    const client = await signedInClient({shell, mac, host, ui})
    await ui.step('Save a copy of the Fetch settings on the box', () => snapshotFetchData({shell, ui}))
    const across = await bring({shell, client, ui, mac, chosen, isLater: true})
    if (!across.needsRestart) return {mac, across}
    const isRecording = await recordsNow({client}).catch(() => true)
    if (!isRecording) await ui.step('Restart the box to use the settings', () => restart({shell, host, mac}))
    return {mac, across: {...across, isRestartLeft: isRecording}}
  })
}

const signedInClient = async ({shell, mac, host, ui}) => {
  const login = await ui.step('Read the TVHeadend login from the box',
    () => boxAdminLogin({shell, mac}))
  return createClient({url: `http://${host}:9981`, username: ADMIN_USERNAME, ...login})
}

const recordsNow = async ({client}) =>
  ((await client.call('dvr/entry/grid_upcoming?limit=5000')).entries ?? [])
    .some(({sched_status: status}) => status === 'recording')

export const importFromFetch = async ({options = {}, ...access}) => onOwnBox(access,
  async ({shell, mac}) => {
    const {host, ui} = access
    const client = await signedInClient({shell, mac, host, ui})
    if (!options.dryRun) {
      await ui.step('Save a copy of the Fetch settings on the box',
        () => snapshotFetchData({shell, ui}))
    }
    const plan = await ui.step('Read the Fetch recordings and settings',
      () => planFetchImport({shell, client, includeDeleted: options.includeDeleted}))
    if (plan.source === 'none') {
      throw new Error(plan.isUnread ? SOME_UNREAD : 'No Fetch database or backup files on this box.')
    }
    if (plan.isUnread) ui.warn(SOME_UNREAD)
    showFetchPlan({ui, plan, redact: options.redact})
    if (options.dryRun) return {dryRun: true}
    const done = await applyFetchImport({shell, client, ui, plan, redact: options.redact,
      fixImported: options.fixImported})
    missingLines({renamed: done.nameless}).forEach((line) => ui.warn(line))
    return done
  })
