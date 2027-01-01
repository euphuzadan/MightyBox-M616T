import {withAdvice} from '../../installer/src/ui.js'
import {NO_SOURCES, laterSources, laterSummary} from '../../installer/src/install-choices.js'
import {olderBoxAdvice, phoenixStopAdvice, requireInstallable} from '../../installer/src/install.js'
import {NO_MEMORY_SETTING, SETTING_NOT_USED} from '../../installer/src/memconfig.js'
import {findHiddenBoxes} from '../../installer/src/find-hidden-box.js'
import {reachBox} from '../../installer/src/reach.js'
import {STOPPED_PART_WAY, settingsChanged} from '../../installer/src/fetch-return.js'
import {phaseToShow} from '../../installer/src/uninstall-state.js'
import {reachFailure} from '../../installer/src/reach-words.js'
import {NOT_CONFIRMED, notConfirmed} from '../../installer/src/back-to-fetch.js'
import {finishQuestion} from '../../installer/src/uninstall.js'
import {CODE_AGAIN_QUESTION, CODE_QUESTION, NO_CODE}
  from '../../installer/src/computer-pairing.js'
import {isClearAgreed} from '../../installer/src/clear-fetch-words.js'
import {deleteQuestion} from '../../installer/src/kept.js'
import {hasSourceToOffer, isInstallKey} from '../../installer/src/source-choice.js'
import {problemOf} from '../../installer/src/drive-setup.js'
import {driveName, isEraseAgreed} from '../../installer/src/drive-words.js'
import {showProgress} from '../../installer/src/search-progress.js'
import {reportText} from '../../installer/src/report-text.js'
import {requireStickOut} from '../../installer/src/phoenix-dvr.js'
import {clearFetchOnBox, setUpDriveInBox} from '../../installer/src/manage.js'
import {noSignal, searchUntilAnswered} from '../../installer/src/no-signal.js'
import {noSignalPage} from '../../installer/src/no-signal-words.js'
import {BRING_IN_PHASE, RECORDING_PHASE, SCAN_PHASE} from '../../installer/src/phases.js'
import {waitingImport} from '../../installer/src/waiting-import.js'
import {TelnetError} from '../../installer/src/telnet.js'
import {fakeBoxShell} from './fake-box-shell.js'

const SERVICE_MODE_BOX = {host: '192.0.2.40', kind: 'service-mode',
  addresses: [{host: '192.0.2.40', network: 'Ethernet'}]}
const INSTALLED_BOX = {host: '192.0.2.52', kind: 'installed', mac: '02:00:00:00:00:52',
  version: '0.104.0', tuners: 4, addresses: [{host: '192.0.2.52', network: 'Wi-Fi'}]}
const FAKE_MAC = '02:00:00:00:00:40'
const EMPTY_DRIVE_HOST = '192.0.2.46'
const OTHER_MACS = {'192.0.2.45': '02:00:00:00:00:45', [EMPTY_DRIVE_HOST]: '02:00:00:00:00:46'}
const MOVED_BOX = {host: '192.0.2.41', kind: 'service-mode',
  addresses: [{host: '192.0.2.41', network: 'Ethernet'}]}

const INSTALL_STEPS = [
  'Connect to the box at {host}', 'Check the box',
  'Save the box details and logins on this computer',
  'Back up the boot settings on the box', 'Save a copy of the Fetch settings on the box',
  'Copy Freetvbox to the box', 'Set the Freetvbox start-up picture',
  'Set the boot settings (undone at next boot until confirmed)', 'Restart the box',
  'Wait for the box to come back on the network', 'Reconnect at {host}',
  'Check that everything started after the restart', 'Save the release source for updates',
  'Copy game art',
  'Build Alpine Linux on the box (downloads about 58 MB)',
  'Install the SSH key for this computer', 'Start TVHeadend',
  'Read the TVHeadend login from the box', 'Confirm the boot settings once SSH works',
  'Find TV channels on each frequency (takes 2 to 5 minutes)',
  'Set up TVHeadend and scan channels', 'Record a 30 second test',
  'Wait for TVHeadend to restart with the live channel list',
  'Read the Fetch recordings and settings',
  'Import old Fetch recordings', 'Copy the welcome video',
  'Copy the hard drive message to the box',
  'Restart once more to prove everything starts by itself', 'Read the Wi-Fi address'
]

const WEAK_GROUP = {frequency: 536500000, name: 'SBS', channels: 4}

const NO_SIGNS = {stick: false, files: false, recordings: false, startUpSetting: false}
const PHOENIX_SIGNS = {
  files: {...NO_SIGNS, files: true, recordings: true, startUpSetting: true},
  stick: {...NO_SIGNS, stick: true}
}

const FAKE_FILES = ['boot.sh', 'freetvboxd', 'freetvbox-web', 'alpine-rootfs.tar.gz',
  'freetvbox-games', 'freetvbox-media', 'freetvbox-recorder'].map((name) => `/tmp/sda1/freetvbox/${name}`)

const FAKE_CHANNELS = ['Example TV HD', 'Example TV', 'Harbour Kids', 'Garden Channel', 'Radio Example']

const fakeEvents = (label) => {
  if (label === 'Copy Freetvbox to the box') {
    return FAKE_FILES.map((file, index) => ({kind: 'copy', file, number: index + 1, files: FAKE_FILES.length,
      bytes: (index + 1) * 3e6, total: FAKE_FILES.length * 3e6}))
  }
  if (label.startsWith('Find TV channels')) {
    return [4, 12, 20, 32].map((checked) => ({kind: 'signal-search', stage: 'first', checked,
      total: 32, found: Math.min(5, checked / 4),
      frequencies: [205625000, 212500000, 219500000, 226500000]}))
  }
  if (label.startsWith('Delete the old Fetch')) {
    return [140, 280, 420, 560].map((done) => ({kind: 'clear', done, total: 560,
      freed: `${Math.round(707 * done / 560)} GB`, text: `${done} of 560 deleted`}))
  }
  if (!label.startsWith('Set up TVHeadend')) return []
  return FAKE_CHANNELS.map((name, index) => ({kind: 'channels', done: index + 1,
    total: FAKE_CHANNELS.length, channels: FAKE_CHANNELS.slice(0, index + 1), added: [name]}))
}

const playEvents = async ({ui, label, pauseMs}) => {
  for (const event of fakeEvents(label)) {
    if (['copy', 'clear'].includes(event.kind)) ui.progress(event)
    else showProgress({ui, event})
    await new Promise((resolve) => setTimeout(resolve, pauseMs))
  }
}

const UNINSTALL_STEPS = ['Connect to the box at {host}', 'Read what the uninstall would do',
  'Copy the uninstall start-up files to the box', 'Read the settings to keep',
  'Start the uninstall and restart the box']

const BRING_IN_STEPS = ['Connect to the box at {host}', 'Read the TVHeadend login from the box',
  'Save a copy of the Fetch settings on the box', 'Read the Fetch recordings and settings',
  'Import old Fetch recordings']

const CLEAR_FETCH_STEPS = ['Connect to the box at {host}', 'Look for old Fetch recordings',
  'Delete the old Fetch recordings']

const OLD_FETCH_FILES = {recordings: 560, files: 1680, bytes: 707 * 1024 ** 3, staysBytes: 189 * 1024 ** 3, freeKb: 33 * 1024 ** 2,
  sizeKb: 931 * 1024 ** 2}

const LEFT_PLAN = {source: 'websql',
  recordings: Array(32).fill({}), series: Array(14).fill({action: 'create'}),
  favourites: Array(9).fill({channel: {}}), existingFavourites: Array(12).fill(''),
  settings: [], parental: null}

const FINISH_STEPS = ['Connect to the box at {host}', 'Run the remaining uninstall steps']

const DRIVE_SET_UP_STEPS = ['Connect to the box at {host}', 'Check the box',
  'Check again that the hard drive is empty', 'Set up the hard drive',
  'Write and read a test file on the hard drive']

const FAKE_DRIVE = {state: 'empty', model: 'WDC WD10EURX-63U', sectors: '1953525168',
  name: 'WDC WD10EURX-63U, 1 TB', isBig: false}

const usedDrive = ({model, sectors, ...rest}) => ({state: 'used', model, sectors,
  name: driveName({model, sectors}), isBig: Number(sectors) > 1953525168, kinds: [],
  hasFetchTrace: false, isCut: false, print: 'a'.repeat(32), ...rest})

const FAKE_DRIVES = {
  empty: FAKE_DRIVE,
  used: usedDrive({model: 'ST1000DM010-2EP102', sectors: '1953525168', kinds: ['windows']}),
  'used-fetch': usedDrive({model: FAKE_DRIVE.model, sectors: FAKE_DRIVE.sectors, kinds: ['windows'],
    hasFetchTrace: true}),
}

const KNOWN_BOX = {tuners: 4, installed: false, firmware: {id: 'known', name: 'M616T'}, hashes: {},
  identity: {model: 'M616T', chips: ['brcm,bcm7439b0'], tuners: 4, factoryVersion: '1.0.1832',
    boltVersion: '1.29.2685'}}

const ERASE_STEPS = ['Connect to the box at {host}', 'Check the box', 'Check the hard drive again',
  'Erase the hard drive', 'Set up the hard drive', 'Write and read a test file on the hard drive']

export const createFakeCore = ({env = process.env} = {}) => {
  const stepMs = Number(env.FREETVBOX_FAKE_STEP_MS ?? 250)
  const failures = new Set((env.FREETVBOX_FAKE_FAIL ?? '').split(',').filter(Boolean))
  const outcomes = (env.FREETVBOX_FAKE_OUTCOMES ?? '').split(',').filter(Boolean)
  const deleted = []
  const old = {fetchFiles: env.FREETVBOX_FAKE_OLD_FETCH === '1' ? OLD_FETCH_FILES : null}
  const drives = (env.FREETVBOX_FAKE_DRIVE ?? '').split(',').filter(Boolean)
  const notes = new Map(env.FREETVBOX_FAKE_UNFINISHED ? [[INSTALLED_BOX.mac,
    {action: env.FREETVBOX_FAKE_UNFINISHED, answers: {source: 'fresh', 'import-recordings': true},
      backupFile: null}]] : [])
  if (env.FREETVBOX_FAKE_STOPPED_SERVICE === '1') {
    notes.set(FAKE_MAC, {action: 'install', backupFile: null,
      withoutTv: env.FREETVBOX_FAKE_CHOSE_WITHOUT_TV === '1', answers: {source: 'fresh',
      ...(env.FREETVBOX_FAKE_SAID_NO === '1' && {'import-recordings': false})},
      ...(env.FREETVBOX_FAKE_SETTINGS_CAME === '1' && {settingsCame: true})})
  }
  const searches = {count: 0, checks: 0, ofAnyKind: 0}
  const hungChecks = (env.FREETVBOX_FAKE_HUNG_CHECKS ?? '').split(',').filter(Boolean).map(Number)
  const neverStarts = env.FREETVBOX_FAKE_OLDER === 'files'
  const box = {uninstall: env.FREETVBOX_FAKE_UNINSTALL ?? null}
  const fetchFailures = Array(Number(env.FREETVBOX_FAKE_FETCH_FAIL ?? 0)).fill('RUNLEVEL')
  const reportStops = (env.FREETVBOX_FAKE_REPORT ?? '').split(',').filter(Boolean)
  const pause = () => new Promise((resolve) => setTimeout(resolve, stepMs))
  const commandFile = env.FREETVBOX_FAKE_COMMANDS
  const connectTo = (mac) => async () => fakeBoxShell({file: commandFile, mac})

  const runSteps = async ({ui, host, steps}) => {
    for (const template of steps) {
      const label = template.replace('{host}', host)
      await ui.step(label, async () => {
        await pause()
        await playEvents({ui, label, pauseMs: stepMs / 10})
        const failure = [...failures].find((prefix) => label.startsWith(prefix))
        if (!failure) return label.startsWith('Connect') ? fakeShell() : null
        failures.delete(failure)
        throw failureFor(label)
      })
    }
  }

  return {
    findBoxes: async () => {
      await pause()
      if (env.FREETVBOX_FAKE_EMPTY === '1') return []
      searches.count += 1
      if (neverStarts) return [SERVICE_MODE_BOX]
      const isMoved = env.FREETVBOX_FAKE_MOVED === '1' && searches.count > 1
      return isMoved ? [INSTALLED_BOX, MOVED_BOX] : [SERVICE_MODE_BOX, INSTALLED_BOX]
    },
    labelBoxes: async ({boxes}) => boxes.map((found) => (box.uninstall && found.kind === 'service-mode'
      ? {...found, kind: 'unfinished', level: neverStarts ? 'a' : 'b',
        uninstall: phaseToShow({phase: box.uninstall, neverStarts})}
      : env.FREETVBOX_FAKE_HUNG === '1' && found.kind === 'service-mode' ? {...found, isHung: true}
        : env.FREETVBOX_FAKE_SETTINGS_CAME === '1' && found.kind === 'service-mode' ? {...found, mac: FAKE_MAC} : found)),
    unfinishedInstall: async (mac) => notes.get(mac) ?? null,
    noteUnfinishedInstall: async ({mac, ...note}) => { if (mac) notes.set(mac, note) },
    forgetUnfinishedInstall: async (mac) => { notes.delete(mac) },
    goBackToFetch: async () => {
      await new Promise((resolve) => setTimeout(resolve, Number(env.FREETVBOX_FAKE_FETCH_MS ?? stepMs)))
      if (env.FREETVBOX_FAKE_FETCH_CHANGED === '1') throw notConfirmed(settingsChanged())
      if (env.FREETVBOX_FAKE_FETCH_CUT === '1') {
        box.uninstall = 'waiting'
        throw notConfirmed(new Error('The box closed the session.'))
      }
      const name = fetchFailures.pop()
      if (name) throw withAdvice(Object.assign(new Error(NOT_CONFIRMED), {boxDetails: [`${name} is wrong`]}), STOPPED_PART_WAY)
      return {isRestarting: true, ...(env.FREETVBOX_FAKE_FILES_STAY === '1' && {filesStay: true})}
    },
    newestRelease: async () => env.FREETVBOX_FAKE_NEWEST ?? null,
    probeHost: async ({host}) => {
      if (host === INSTALLED_BOX.host) return INSTALLED_BOX
      if (host.startsWith('192.0.2.')) return {host, kind: 'service-mode'}
      return null
    },
    hasUnreachedBox: async () => env.FREETVBOX_FAKE_NEARBY === '1',
    leftoverAddress: async () => env.FREETVBOX_FAKE_LEFTOVER ?? null,
    reachBox: async (args) => {
      await new Promise((resolve) => setTimeout(resolve, Number(env.FREETVBOX_FAKE_REACH_MS ?? 0)))
      return reachBox({...args, ...pretendNetwork({env, pause})})
    },
    findHiddenBoxes: (args) => findHiddenBoxes({...args, ...pretendNetwork({env, pause}),
      ...pretendHidden({env})}),
    check: async ({host, onReadingDrive}) => {
      await pause()
      if (host === '192.0.2.99') {
        throw withAdvice(new Error('This is not a Fetch Mighty (model M616T).'),
          'Freetvbox supports the Fetch Mighty (M616T) only. Nothing was changed.')
      }
      searches.ofAnyKind += 1
      if (hungChecks.includes(searches.ofAnyKind)) {
        throw new TelnetError('Timed out after 15 s waiting for the login prompt.', 'timeout')
      }
      const isAfterFirstCheck = env.FREETVBOX_FAKE_UNREADY === '1' && (searches.checks += 1) > 1
      if (isAfterFirstCheck && searches.count < 2) {
        throw withAdvice(new Error('Freetvbox can\'t go on this box until it restarts (MEMCONFIG boot setting).'),
          'Nothing was changed. Switch the box off and on at the wall. Wait until the TV shows Service ' +
          'Mode, then run install again.')
      }
      if (env.FREETVBOX_FAKE_OLDER === 'files') {
        const olderBox = {mac: FAKE_MAC, hasFiles: true}
        throw withAdvice(Object.assign(new Error(SETTING_NOT_USED), {code: 'memory-setting',
          olderBox, boxDetails: []}), olderBoxAdvice({host, ...olderBox}))
      }
      if (env.FREETVBOX_FAKE_OLDER === 'phoenix') {
        throw withAdvice(Object.assign(new Error('This box started without its memory setting (MEMCONFIG), and ' +
          'it has a PhoenixDVR start-up setting.'), {code: 'memory-setting',
          olderBox: {mac: FAKE_MAC, isPhoenix: true}, boxDetails: []}), phoenixStopAdvice({host, canReturn: true}))
      }
      if (env.FREETVBOX_FAKE_OLDER === '1') {
        throw withAdvice(Object.assign(new Error(NO_MEMORY_SETTING), {code: 'memory-setting',
          olderBox: {mac: FAKE_MAC}, boxDetails: []}), olderBoxAdvice({host}))
      }
      const drive = host === EMPTY_DRIVE_HOST ? 'empty' : drives.at(0)
      if (drive) onReadingDrive?.()
      if (drive === 'keep') throw problemOf({code: 'keep-drive', detail: ''})
      const isInstalled = host === INSTALLED_BOX.host
      return {mac: isInstalled ? INSTALLED_BOX.mac : OTHER_MACS[host] ?? FAKE_MAC, installed: isInstalled, tuners: 4, identity: {model: 'M616T', factoryVersion: '1.0.1832'},
        storage: drive ? {ok: false, drive: FAKE_DRIVES[drive]} : {freeGb: 812.4, sizeGb: 931.5, oldRecordings: 35},
        phoenix: PHOENIX_SIGNS[env.FREETVBOX_FAKE_PHOENIX] ?? null,
        canGoBackToFetch: !isInstalled && env.FREETVBOX_FAKE_NO_RETURN !== '1',
        assessment: {decision: {verdict: env.FREETVBOX_FAKE_TRIAL === '1' ? 'install-trial' : 'install'}}}
    },
    requireInstallable,
    requireStickOut,
    setUpDriveInBox: async ({host, mac, ui, drive, typed}) => {
      if (commandFile) {
        return setUpDriveInBox({host, mac, ui, drive, typed, connect: connectTo(mac),
          look: async () => ({...KNOWN_BOX, mac, storage: {ok: false, drive: FAKE_DRIVES[drives.at(0)]}})})
      }
      const isErase = drive.state === 'used'
      if (isErase && !isEraseAgreed({drive, typed})) throw new Error('The word wasn\'t typed.')
      await runSteps({ui, host, steps: isErase ? ERASE_STEPS : DRIVE_SET_UP_STEPS})
      drives.shift()
      return {freeGb: 931.5}
    },
    readInstallSources: async () => (env.FREETVBOX_FAKE_KEPT === 'unread' ? NO_SOURCES
      : {lastInstall: LAST_INSTALLS[env.FREETVBOX_FAKE_KEPT] ?? null, fetch: FETCH_SOURCE,
        file: null, isUnread: false, hasChannels: env.FREETVBOX_FAKE_CHANNELS === '1'}),
    install: async ({host, ui, options}) => {
      if (options.chosen?.withoutTv || env.FREETVBOX_FAKE_NO_SIGNAL === '1') {
        return installWithoutSignal({ui, host, runSteps, options, isTrial: env.FREETVBOX_FAKE_TRIAL === '1'})
      }
      await runSteps({ui, host, steps: INSTALL_STEPS.slice(0, 23)})
      const across = await pretendAcross({ui, chosen: options.chosen})
      await runSteps({ui, host, steps: INSTALL_STEPS.slice(23)})
      return {address: host, wifiAddress: '192.0.2.41', mac: FAKE_MAC, across,
        remoteLearnt: env.FREETVBOX_FAKE_REMOTE_SETUP !== '1', welcomeWaits: true,
        tvhUrl: `http://${host}:9981`,
        summary: {channels: 34, alpine: {isUpdated: env.FREETVBOX_FAKE_OFFLINE !== '1'}, weakGroups: env.FREETVBOX_FAKE_WEAK === '1' ? [WEAK_GROUP] : []}}
    },
    uninstall: async ({host, ui, options}) => {
      if (options.finish) {
        if (options.askToFinish && !await ui.confirm(finishQuestion('b'))) return {cancelled: true}
        await runSteps({ui, host, steps: FINISH_STEPS})
        return {mac: FAKE_MAC, level: 'b', finished: true}
      }
      await runSteps({ui, host, steps: UNINSTALL_STEPS})
      return {mac: INSTALLED_BOX.mac, level: options.keepRecordings ? 'a' : 'b', keptCopy: null}
    },
    followUninstall: async ({mac, onStage, onDetail, isStopped}) => {
      onDetail('Putting Fetch recordings back')
      await pause()
      const outcome = outcomes.shift() ?? 'fetch'
      while (outcome === 'endless' && !isStopped()) await new Promise((resolve) => setTimeout(resolve, 20))
      if (outcome === 'endless') return {outcome: 'silent'}
      if (outcome === 'stopped') {
        return {outcome, level: 'a', reason: 'A Fetch recording is missing.'}
      }
      if (outcome !== 'fetch') return {outcome}
      onStage('fetch')
      await pause()
      return {outcome, by: 'cable', filesStay: false, proof: {mac, by: 'cable'}}
    },
    cleanUpComputer: async ({mac, proof}) => {
      if (proof?.mac !== mac) throw new Error('No proof, so nothing was deleted.')
      return {loginDeleted: true, artDeleted: true, settingsKept: true}
    },
    findReturnedBoxes: async () => (env.FREETVBOX_FAKE_RETURNED === '1'
      ? [{mac: INSTALLED_BOX.mac, by: 'wifi'}] : []),
    readBoxFacts: async ({ui}) => {
      await pause()
      if (env.FREETVBOX_FAKE_NEW_COMPUTER === '1' && !ui) {
        return {signedIn: false, recordings: null, kept: null, sources: null, summary: null,
          canFinish: false}
      }
      if (env.FREETVBOX_FAKE_NEW_COMPUTER === '1') await askForCode({ui})
      const sets = env.FREETVBOX_FAKE_KEPT === '1' && !deleted.length ? [LAST_INSTALL_SET] : []
      const sources = laterSources({sets,
        plan: env.FREETVBOX_FAKE_FETCH_UNREAD === '1' ? {source: 'none', isUnread: true}
          : env.FREETVBOX_FAKE_NOTHING_LEFT === '1' ? {source: 'none'} : LEFT_PLAN})
      return {signedIn: true, recordings: 14, kept: {recordings: sets.length * 12}, sources,
        fetchFiles: old.fetchFiles,
        summary: hasSourceToOffer(sources) ? laterSummary(sources) : null,
        canFinish: env.FREETVBOX_FAKE_NEW_COMPUTER !== '1'}
    },
    readBoxReport: async () => {
      await pause()
      const reportStop = reportStops.shift()
      if (reportStop) throw Object.assign(new Error('Fake report stop.'), {reportStop})
      return {text: reportText({report: FAKE_REPORT}), isShort: env.FREETVBOX_FAKE_SHORT_REPORT === '1'}
    },
    bringInOnBox: async ({host, ui, chosen}) => {
      await runSteps({ui, host, steps: BRING_IN_STEPS})
      return {mac: INSTALLED_BOX.mac, across: await pretendAcross({ui, chosen})}
    },
    clearFetchOnBox: async ({host, mac, ui, typed}) => {
      if (commandFile) return clearFetchOnBox({host, mac, ui, typed, connect: connectTo(mac)})
      if (!isClearAgreed(typed)) throw new Error('The word wasn\'t typed.')
      await runSteps({ui, host, steps: CLEAR_FETCH_STEPS})
      old.fetchFiles = null
      return {recordings: 560, bytes: OLD_FETCH_FILES.bytes, staysBytes: OLD_FETCH_FILES.staysBytes, freeKb: 740 * 1024 ** 2}
    },
    deleteKeptOnBox: async ({ui, ids}) => {
      if (!await ui.confirm(deleteQuestion([{...LAST_INSTALL_SET, date: LAST_INSTALL.savedOn}]))) {
        return {cancelled: true}
      }
      deleted.push(...ids)
      return {deleted: true}
    },
    findBoxAgain: async () => null,
    connectToBox: async () => fakeShell()
  }
}

const installWithoutSignal = async ({ui, host, runSteps, options, isTrial}) => {
  const search = INSTALL_STEPS.findIndex((step) => step.startsWith('Find TV channels'))
  await runSteps({ui, host, steps: INSTALL_STEPS.slice(0, search)})
  const found = await searchUntilAnswered({ui, withoutTv: options.chosen?.withoutTv, page: () => noSignalPage({channels: 0, isTrial, waitsForImport: true}),
    search: async () => {
      await runSteps({ui, host, steps: [INSTALL_STEPS[search]]})
      throw noSignal()
    },
    prepare: async ({isSkipped = false} = {}) => {
      if (!isSkipped) return {}
      ui.skipPhase(SCAN_PHASE)
      await runSteps({ui, host, steps: ['Finish the TVHeadend set-up without TV channels']})
    },
    resume: async () => {}})
  ui.skipPhase(RECORDING_PHASE)
  ui.skipPhase(BRING_IN_PHASE)
  await runSteps({ui, host, steps: INSTALL_STEPS.slice(-4)})
  return {address: host, wifiAddress: '192.0.2.41', mac: FAKE_MAC, across: found, isWithoutTv: true,
    ...waitingImport(options.chosen),
    needsTvTest: isTrial, remoteLearnt: true, welcomeWaits: true, summary: {channels: 0, weakGroups: []}}
}

export const FAKE_REPORT = {host: INSTALLED_BOX.host, collected: '2026-12-29T01:15:00.000Z',
  freetvbox: INSTALLED_BOX.version, storage: {ok: true, sizeGb: 931, freeGb: 812},
  'boot.log': 'STAGE network uptime=3\nSTAGE data uptime=6\nBOOT_HOOK done uptime=8'}

const askForCode = async ({ui}) => {
  for (const question of [CODE_QUESTION, CODE_AGAIN_QUESTION, CODE_AGAIN_QUESTION]) {
    const code = await ui.ask(question)
    if (!code) throw Object.assign(new Error('No code was typed.'), {code: NO_CODE})
    if (code !== '000000') return
  }
}

const pretendNetwork = ({env, pause}) => {
  const state = {isAdded: false}
  const failure = env.FREETVBOX_FAKE_REACH_FAIL
  const failAt = (reasons, details) => {
    if (reasons.includes(failure)) throw reachFailure({reason: failure, ...details})
  }
  return {
    answerMs: 0,
    note: {write: async () => {}, forget: async () => {}, leftover: async () => null,
      current: async () => null, keep: async () => {}},
    probe: async ({host}) => {
      if (host === INSTALLED_BOX.host) return INSTALLED_BOX
      const isAnswering = host.startsWith('192.0.2.') || (state.isAdded && host.startsWith('10.'))
      return isAnswering ? {host, kind: 'service-mode'} : null
    },
    cards: async () => [{id: 'en0', name: 'en0', isMain: true}],
    interfaces: () => ({en0: [{family: 'IPv4', address: '192.0.2.10', netmask: '255.255.255.0'}]}),
    listAddresses: async () => [],
    macsNear: async () => ['0c:56:5c:00:00:40'],
    readNeighbours: async () => '',
    readStatus: async () => null,
    cardKinds: async () => ['Wi-Fi'],
    telnetOverIpv6: async () => 'refused',
    addAddress: async (details) => {
      await pause()
      failAt(['cancelled', 'refused', 'unavailable', 'address-taken'], details)
      state.isAdded = true
      return {release: async () => {
        state.isAdded = false
        return failure !== 'leftover'
      }}
    },
    giveAddress: async (details) => {
      await pause()
      failAt(['no-reply', 'no-lease', 'not-here', 'other-network'], details)
      return SERVICE_MODE_BOX.host
    }
  }
}

const pretendHidden = ({env}) => {
  const hidden = env.FREETVBOX_FAKE_HIDDEN === '2' ? HIDDEN_BOXES : HIDDEN_BOXES.slice(0, 1)
  return {
    listenMs: 0,
    settleMs: 0,
    pauseMs: 1,
    macsNear: async () => hidden.map(({mac}) => mac),
    readNeighbours: async () => env.FREETVBOX_FAKE_HIDDEN === '0' ? ''
      : hidden.map(({host, mac}) => `? (${host}) at ${mac} on en0 ifscope [ethernet]`).join('\n'),
    readMac: async ({host}) => hidden.find((box) => box.host === host)?.mac ?? null,
    sourceFor: async () => null,
    callPortmap: () => ({close: () => {}}),
    isUsed: async () => false,
    ...(env.FREETVBOX_FAKE_HIDDEN === '2' && {
      giveAddress: async ({host}) => hidden.find((box) => box.host === host).home})
  }
}

const HIDDEN_BOXES = [
  {host: '10.204.236.90', mac: '0c:56:5c:00:1a:2b', home: '192.0.2.40'},
  {host: '10.7.8.9', mac: '0c:56:5c:00:3c:4d', home: '192.0.2.77'}
]

const LAST_INSTALL_ID = '202612211040'
const LAST_INSTALL = {sets: [{id: LAST_INSTALL_ID, recordings: 12, hasSettings: true}], recordings: 12, savedOn: '21 December 2026, 9:40 pm',
  savedAt: Date.parse('2026-12-21T10:40:00Z'), isOnComputer: false, hasSettings: true,
  isRest: false}
const LAST_INSTALL_SET = {id: LAST_INSTALL_ID, recordings: 12, hasSettings: true, isRest: false, onBox: true}
const EARLIER_INSTALL = {id: '202611020915', savedOn: '2 November 2026, 8:15 pm',
  savedAt: Date.parse('2026-11-02T09:15:00Z'), isOnComputer: false, hasSettings: true, isRest: false}
const LAST_INSTALLS = {1: LAST_INSTALL,
  2: {...LAST_INSTALL, earlier: [EARLIER_INSTALL]},
  computer: {...LAST_INSTALL, recordings: 0, isOnComputer: true}}

const FETCH_SOURCE = {recordings: 32, series: 14, favourites: 19, hasSettings: true,
  hasParentalLock: true}

const NOT_BROUGHT = {brought: false}
const SETTINGS_BACK = {brought: true, settings: true, favourites: 16, rules: 9}

const pretendAcross = async ({ui, chosen}) => {
  if (!chosen) return null
  const {answers, sources} = chosen
  const isLast = isInstallKey(answers.source)
  const keptRecordings = answers['restore-recordings'] ? sources.lastInstall.recordings : 0
  if (answers['import-favourites']) {
    await ui.choose('Which channel is Fetch favourite 8?', ['3 SBS ONE HD', '30 SBS ONE'], 0,
      {key: 'favourite-tie', label: 'Fetch favourite 8'})
  }
  const count = (key, size) => (answers[key] ? size : 0)
  return {answers, sources,
    kept: isLast || keptRecordings
      ? {...(isLast && SETTINGS_BACK), brought: true, settings: isLast, recordings: keptRecordings} : NOT_BROUGHT,
    file: answers.source === 'file' ? SETTINGS_BACK : NOT_BROUGHT,
    fetch: {plan: {series: [], favourites: [], parental: null}, done: {
      recordings: count('import-recordings', 32), series: count('import-series', 14),
      favourites: count('import-favourites', 19), settings: count('import-settings', 1),
      parental: count('import-parental', 1)}}}
}

const fakeShell = () => ({run: async () => ({code: 0, output: ''}), close: () => {}})

const failureFor = (label) => {
  if (label.startsWith('Find TV channels')) {
    return withAdvice(new Error('No TV signal on any frequency.'),
      'Check the aerial cable is plugged into the box\'s RF IN socket, then run install again.')
  }
  return withAdvice(new Error(`Fake failure at "${label}".`), 'Run install again.')
}
