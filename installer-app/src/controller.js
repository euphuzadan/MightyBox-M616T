import {withoutSecrets} from '../../installer/src/safe-text.js'
import {regionForTimeZone} from '../../installer/src/regions.js'
import {packagesNotice} from '../../installer/src/finish-words.js'
import {withoutTvLines} from '../../installer/src/scan-words.js'
import {faintChannelsNotice, weakChannelsNotice} from '../../installer/src/weak-channels.js'
import fs from 'node:fs/promises'
import path from 'node:path'
import {inCodeBlock} from '../../installer/src/report-text.js'
import {createReach} from './reach-controller.js'
import {createGuiUi, SSH_STOP} from './gui-ui.js'
import {NO_SIGNAL} from '../../installer/src/no-signal-words.js'
import {choiceWords, NO_RUN_LOG, withRunLog} from '../../installer/src/run-log.js'
import {describeReportFailure} from './report-words.js'
import {BUG_REPORT, describeFailure, markExact} from './advice.js'
import {clearFetchPlan, drivePlan, erasePlan, installPlan, uninstallPlan, finishPlan, followPlan, bringInPlan, FOLLOW_LABEL,
  FETCH_LABEL}
  from '../../installer/src/phases.js'
import {UNINSTALL_LOST, NOT_RESTARTED} from '../../installer/src/uninstall.js'
import {CHECK_AGAIN_MS, NO_REPLY_MS} from '../../installer/src/follow-uninstall.js'
import {anotherBox, sameMac} from '../../installer/src/same-box.js'
import {withAdvice} from '../../installer/src/ui.js'
import {READING_DRIVE} from '../../installer/src/install.js'
import {FREETVBOX_REMOVED} from '../../installer/src/ssh-stop.js'
import {TRIAL_STOPS} from '../../installer/src/trial-stops.js'
import {NO_CODE} from '../../installer/src/computer-pairing.js'
import {shortProblemOf} from '../../installer/src/drive-setup.js'
import {DRIVE_GUIDE, dataLine, eraseAdvice, eraseWarning, eraseWordFor, isDoubtful} from '../../installer/src/drive-words.js'
import {UNFINISHED} from '../../installer/src/uninstall-target.js'
import {isAnotherVersion} from '../../installer/src/another-version.js'
import {phoenixNotice} from '../../installer/src/phoenix-dvr.js'
import {plainWords} from '../../installer/src/reach-words.js'
import {SETTINGS_CHANGED} from '../../installer/src/fetch-return.js'
import {NO_SOURCES, fileSource} from '../../installer/src/install-choices.js'
import {readBackupFile} from '../../installer/src/backup-file.js'
import {hasNoReply} from '../../installer/src/no-reply-words.js'
import {noteForThisBox} from '../../installer/src/unfinished-install.js'
import {answersFor, answersOf, areSettingsBack, chosenInstall, installsIn, isInstallKey, onlyAgreed} from '../../installer/src/source-choice.js'
import {otherFetchLine, spaceWords} from '../../installer/src/clear-fetch-words.js'
import {cameBackOf} from '../../installer/src/came-back.js'

const IPV4 = /^(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/
const PROBE_MS = 3000
const FIND_AGAIN_SECONDS = 30

export const createController = ({core, appVersion, emit, platform = process.platform,
  writeClipboard = () => {}, runLog = NO_RUN_LOG}) => {
  const prompts = new Map()
  const state = {running: false, nextPrompt: 1, last: null, backup: null, backupFile: null, backupMac: null,
    canCarryOn: false, stickAllowedOn: null, isWaitStopped: false, drive: null, sources: null,
    check: null, isFileGone: false, note: null, reading: null, reportText: null, sshPrompt: null, signalPrompt: null}

  const prompt = (question) => new Promise((resolve) => {
    const id = state.nextPrompt++
    prompts.set(id, resolve)
    if (question.kind === SSH_STOP) state.sshPrompt = id
    if (question.kind === NO_SIGNAL) state.signalPrompt = {id, page: question.page}
    emit({type: 'prompt', id, ...question})
  })

  const answerPrompt = ({id, answer}) => {
    const resolve = prompts.get(id)
    if (!resolve) return {error: 'unknown-prompt'}
    prompts.delete(id)
    if (state.sshPrompt === id) state.sshPrompt = null
    if (state.signalPrompt?.id === id) state.signalPrompt = null
    resolve(answer ?? null)
    return {}
  }

  const findBoxes = async () => {
    runLog.begin('find')
    const boxes = await viewBoxes(await core.findBoxes())
    runLog.note(`search of this network: ${boxes.map(({kind}) => kind).join(', ') || 'no boxes'}`)
    return {boxes}
  }

  const viewBoxes = async (found) => {
    const boxes = await core.labelBoxes({boxes: found})
    const newest = await newestFor(boxes)
    return Promise.all(boxes.map((box) => withUnfinished(boxView({found: box, appVersion, newest}))))
  }

  const newestFor = async (boxes) => boxes.some((found) => isNewerThanApp({found, appVersion}))
    ? core.newestRelease() : null

  const withUnfinished = async (view) => ({...view,
    unfinished: UNINSTALLING.includes(view.kind) ? null : await core.unfinishedInstall(view.mac)})

  const connect = async ({address}) => {
    const host = String(address ?? '').trim()
    if (!IPV4.test(host)) return {error: 'invalid-address', host}
    runLog.begin('connect')
    const found = await core.probeHost({host, timeoutMs: PROBE_MS})
    runLog.note(`reply from the typed address: ${found?.kind ?? 'none'}`)
    if (!found) return {error: 'no-answer', host}
    const [labelled] = await core.labelBoxes({boxes: [found]})
    return {box: await withUnfinished(boxView({appVersion, newest: await newestFor([labelled]),
      found: {...labelled, addresses: [{host, network: 'Ethernet'}]}}))}
  }

  const dropPrompts = () => [...prompts.keys()].forEach((id) => answerPrompt({id, answer: null}))

  const {hasNearbyBox, leftoverAddress, reach, findHidden, cancelReach} = createReach({core, prompt,
    dropPrompts, emit, platform, viewBoxes, connect, runLog})

  const checkBox = ({host}) => {
    if (state.check?.host === host) return state.check.reply
    const check = {host, reply: readBox({host}).finally(() => {
      if (state.check === check) state.check = null
    })}
    state.check = check
    return check.reply
  }

  const readBox = async ({host}) => {
    runLog.begin('check')
    const ui = withRunLog({runLog, ui: createGuiUi({plan: installPlan, emit: () => {}, prompt})})
    try {
      state.drive = null
      const facts = await core.check({host, ui,
        onReadingDrive: () => emit({type: 'connecting', text: READING_DRIVE})})
      if (state.backup && !sameMac(state.backupMac, facts.mac)) setBackup({})
      core.requireInstallable(facts.assessment)
      await core.requireStickOut({signs: facts.phoenix, ui})
      state.stickAllowedOn = facts.phoenix?.stick ? facts.mac : null
      if (facts.storage.drive) {
        state.drive = {...facts.storage.drive, host, mac: facts.mac}
        return {drive: driveView(facts)}
      }
      const found = await core.readInstallSources({host, mac: facts.mac}).catch(() => NO_SOURCES)
      state.sources = {mac: facts.mac, list: {...found, isInstalled: Boolean(facts.installed)}}
      return {facts: factsView(facts), sources: sourcesOf(state),
        unfinished: await noteForThisBox({mac: facts.mac, isInstalled: facts.installed,
          read: core.unfinishedInstall, forget: core.forgetUnfinishedInstall})}
    } catch (error) {
      runLog.note(`the box check stopped: ${withoutSecrets(error.message)}`)
      const failure = describeFailure(error)
      noteBoxDetails(error)
      return {error: {...failure, boxProblem: shortProblemOf(error), olderBox: error.olderBox ?? null,
        isNoReply: hasNoReply(error) || hasNoReply(error.cause),
        hasLog: failure.advice.includes(BUG_REPORT),
        hasDiscussion: /discussion on GitHub/.test(failure.advice),
        hasGuide: Boolean(error.advice?.includes(DRIVE_GUIDE))}}
    } finally {
      ui.closeShells()
    }
  }

  const noteBoxDetails = (error) =>
    (error.boxDetails ?? error.cause?.boxDetails)?.forEach((line) => runLog.note(withoutSecrets(line)))

  const setBackup = ({backup = null, file = null, mac = null}) =>
    Object.assign(state, {backup, backupFile: file, backupMac: mac})

  const chooseBackup = async ({file}) => {
    if (!file) return {}
    try {
      setBackup({backup: await readBackupFile(file), file, mac: state.sources?.mac})
      return {file: fileSource(state.backup)}
    } catch (error) {
      return {error: describeFailure(error)}
    }
  }

  const readFacts = async ({host, mac, mayAsk = false}) => {
    const ui = createGuiUi({plan: bringInPlan, emit: () => {}, prompt})
    try {
      const facts = await core.readBoxFacts({host, mac, ...(mayAsk && {ui})})
      if (facts.sources) state.sources = {mac, list: facts.sources}
      return {facts}
    } catch (error) {
      return {error: describeFailure(error), cancelled: codeOf(error) === NO_CODE}
    } finally {
      ui.closeShells()
    }
  }

  const deleteKept = async ({host, mac}) => {
    const {lastInstall} = state.sources?.list ?? {}
    if (state.running || !lastInstall || !sameMac(state.sources.mac, mac)) return {cancelled: true}
    const ui = createGuiUi({plan: bringInPlan, emit: () => {}, prompt})
    try {
      return await core.deleteKeptOnBox({host, mac, ui, ids: lastInstall.sets.map(({id}) => id)})
    } catch (error) {
      if (codeOf(error) === NO_CODE) return {cancelled: true}
      return {error: describeFailure(error)}
    } finally {
      ui.closeShells()
    }
  }

  const readReport = ({host, mac}) => {
    if (state.running) return {error: {message: 'The installer is already working on a box.'}}
    if (state.reading?.host === host) return state.reading.reply
    const reading = {host, reply: runLog.run({name: 'report', work: () => readReportOf({host, mac})})
      .finally(() => {
        if (state.reading === reading) state.reading = null
      })}
    state.reading = reading
    return reading.reply
  }

  const readReportOf = async ({host, mac}) => {
    try {
      const {text, isShort = false} = await core.readBoxReport({mac, host: await resolveHost({core, host, mac})})
      state.reportText = text
      return {text, isShort}
    } catch (error) {
      runLog.note(`the report stopped: ${withoutSecrets(error.message)}`)
      return {error: describeReportFailure(error)}
    }
  }

  const copyReport = () => {
    if (state.reportText) writeClipboard(inCodeBlock(state.reportText))
    return {}
  }

  const saveReport = async ({file}) => {
    if (!file || !state.reportText) return {}
    try {
      await fs.writeFile(file, `${state.reportText}\n`)
      return {saved: {name: path.basename(file), folder: path.basename(path.dirname(file))}}
    } catch (error) {
      runLog.note(`the report file was not written: ${error.code ?? 'unknown'}`)
      return {isNotSaved: true}
    }
  }

  const goBackToFetch = (args) => state.running
    ? {error: {message: 'The installer is already working on a box.'}}
    : runLog.run({name: BACK_TO_FETCH, work: () => startFetchAgain(args)})

  const startFetchAgain = async ({host, mac}) => {
    const ui = withRunLog({runLog, ui: createGuiUi({plan: installPlan, emit: () => {}, prompt})})
    if (!await prompt(BACK_TO_FETCH_QUESTION) || state.running) return {cancelled: true}
    Object.assign(state, {running: true, last: {host, action: BACK_TO_FETCH, ui, failure: null}})
    emit({type: 'going-back'})
    try {
      const result = await core.goBackToFetch({host, mac, ui,
        onStage: (text) => emit({type: 'going-back', text: `${text}…`})})
      await core.forgetUnfinishedInstall(mac)
      return result?.filesStay ? {filesStay: true} : {}
    } catch (error) {
      state.last.failure = describeFailure(error)
      noteBoxDetails(error)
      return {error: {...state.last.failure, mustStayOn: codeOf(error) === SETTINGS_CHANGED,
        hasLog: state.last.failure.advice.includes(BUG_REPORT)}}
    } finally {
      ui.closeShells()
      state.running = false
    }
  }

  const cleanUpReturned = async ({macs = []} = {}) => {
    if (state.running) return {cleaned: 0}
    const proofs = await core.findReturnedBoxes({presentMacs: macs}).catch(() => [])
    if (state.running) return {cleaned: 0}
    const results = await Promise.all(proofs.map((proof) =>
      core.cleanUpComputer({mac: proof.mac, proof}).catch(() => null)))
    return {cleaned: results.filter((result) => result?.loginDeleted).length}
  }

  const noteInstall = async ({action, mac, answers, isCarryingOn, withoutTv}) => {
    state.canCarryOn = false
    if (!INSTALLS.includes(action)) return core.forgetUnfinishedInstall(mac)
    const earlier = await core.unfinishedInstall(mac)
    state.canCarryOn = Boolean(earlier)
    if (!isCarryingOn && state.sources) state.sources.chosenId = null
    state.note = isCarryingOn && earlier ? {settingsCame: earlier.settingsCame, installId: earlier.installId}
      : {settingsCame: false, installId: installIdOf({state, mac, answers})}
    const isFromFile = answers?.source === 'file'
    const file = (isFromFile && isCarryingOn && earlier?.backupFile) || null
    state.isFileGone = false
    if (file && !hasSettingsBack({state, mac}) && (!state.backup || file !== state.backupFile)) {
      const backup = await readBackupFile(file).catch(() => null)
      if (!backup && !withoutTv) throw backupGone(file)
      state.isFileGone = !backup
      setBackup(backup ? {file, mac, backup} : {})
    }
    await core.noteUnfinishedInstall({mac, action, answers, withoutTv: action === 'install' && withoutTv,
      backupFile: isFromFile ? state.backupFile ?? file : null, ...state.note})
  }

  const readSourcesAgain = async ({host, mac, action, answers, withoutTv}) => {
    const reader = {install: checkBox, 'bring-in': readFacts}[action]
    if (!reader || !state.sources) return
    const {sources: before} = state
    const {error, facts, sources} = await reader({host, mac})
    if (error) throw withAdvice(new Error(error.message), error.advice)
    const found = action === 'install' ? sources : facts.sources
    if (!found || found.isUnread) {
      state.sources = before
      if (withoutTv) return
      throw withAdvice(new Error('The recordings and settings on the hard drive couldn’t be read.'),
        'Wait a minute, then click Try again.')
    }
    state.sources.chosenId = before.chosenId ?? (action === 'install' ? state.note?.installId : null) ??
      chosenInstall({sources: before.list, source: answers?.source})?.id
  }

  const run = async (args) => {
    if (state.running) return {error: {message: 'The installer is already working on a box.'}}
    const task = Object.hasOwn(TASKS, args.action) ? TASKS[args.action] : null
    if (!task) return {error: {message: 'The installer does not have that action.'}}
    return runLog.run({name: args.action, work: () => {
      const words = [choiceWords(args.answers), args.withoutTv && 'without TV channels'].filter(Boolean).join(', ')
      if (words) runLog.note(`choices: ${words}`)
      return runTask({...args, task})
    }})
  }

  const runTask = async ({task, host, mac, action, keep, answers, level, typed, checkAgain,
    isCarryingOn = false, withoutTv = false}) => {
    Object.assign(state, {running: true, isWaitStopped: false})
    const ui = withRunLog({runLog, ui: createGuiUi({plan: task.plan, emit, prompt,
      answers: task.picksAlone ? {} : null})})
    const failed = state.last
    state.last = {host, action, ui, failure: null}
    try {
      if (!['follow', 'bring-in', 'clear-fetch', 'drive', 'erase-drive'].includes(action)) {
        await noteInstall({action, mac, answers, isCarryingOn, withoutTv})
      }
      const target = task.staysPut ? host : await resolveHost({core, host, mac})
      state.last.host = target
      emit({type: 'start', action, host: target, phases: task.plan.phases})
      if (isCarryingOn && failed?.failure && failed.action === action) {
        await readSourcesAgain({host: target, mac, action, answers, withoutTv})
      }
      const result = await task.work({core, ui, state, host: target, startedAt: host, mac, keep,
        answers, level, typed, checkAgain, isCarryingOn, withoutTv, appVersion,
        isStopped: () => state.isWaitStopped})
      if (result?.cancelled) {
        if (INSTALLS.includes(action) && !state.canCarryOn) await core.forgetUnfinishedInstall(mac)
        return {cancelled: true}
      }
      if (INSTALLS.includes(action)) await core.forgetUnfinishedInstall(mac)
      if (!result.outcome || result.outcome === 'fetch') ui.finish()
      state.last.webApp = result.webApp ?? null
      return {result}
    } catch (error) {
      if (codeOf(error) === NO_CODE) {
        if (INSTALLS.includes(action) && !state.canCarryOn) await core.forgetUnfinishedInstall(mac)
        return {cancelled: true}
      }
      const failure = describeFailure(error)
      noteBoxDetails(error)
      state.last.failure = failure
      const isUntouched = INSTALLS.includes(action) && ui.phase() < 1 && !state.canCarryOn
      if (isUntouched || codeOf(error) === FREETVBOX_REMOVED) await core.forgetUnfinishedInstall(mac)
      ui.fail(failure)
      return {error: failure, ...(codeOf(error) === NOT_RESTARTED && {retry: 'follow'}),
        ...(TRIAL_STOPS[codeOf(error)] && {trial: TRIAL_STOPS[codeOf(error)]})}
    } finally {
      ui.closeShells()
      state.running = false
    }
  }

  const stopWaiting = () => {
    state.isWaitStopped = true
    return {}
  }

  const details = ({hasResult = false} = {}) => {
    const lines = hasResult ? resultLines(state.last) : []
    const text = [...lines, runLog.copyText()].join('\n')
    writeClipboard(text)
    return {text}
  }

  return {findBoxes, connect, checkBox, goBackToFetch, readFacts, cleanUpReturned, chooseBackup,
    deleteKept, readReport, copyReport, saveReport, run, stopWaiting,
    answerPrompt, details, hasNearbyBox, leftoverAddress, reach, findHidden, cancelReach,
    isRunning: () => state.running,
    signalPage: () => state.signalPrompt?.page ?? null,
    isOnSshPage: () => state.sshPrompt !== null,
    runningAction: () => (state.running ? state.last?.action ?? null : null),
    runningStep: () => state.last?.ui.phase() ?? 0}
}

const sourcesOf = ({sources, backup}) =>
  ({...sources.list, file: backup ? fileSource(backup) : null})

const installBox = (args) => installWith({...args,
  chosen: {...chosenFor({...args, isLater: false}), withoutTv: args.withoutTv,
    isFileGone: args.state.isFileGone}})

const updateBox = (args) => installWith({...args, chosen: null})

const chosenFor = ({state, mac, answers: given, isLater, isCarryingOn = false, withoutTv = false}) => {
  const isBack = isCarryingOn && hasSettingsBack({state, mac})
  const answers = withoutTv || isBack ? withoutMissingFile({state, answers: answersOf(given)}) : answersOf(given)
  const isSameBox = state.sources && sameMac(state.sources.mac, mac) &&
    Boolean(state.sources.list.isLater) === isLater
  const isFileGone = answers?.source === 'file' && !state.backup
  if (!answers || !isSameBox || isFileGone) {
    throw withAdvice(new Error('The installer doesn\'t have your choices for this box.'),
      'Search for the box again and choose it.')
  }
  const sources = sourcesOf(state)
  return {answers: isCarryingOn ? stillThere({answers, sources, isBack,
    chosenId: state.sources.chosenId ?? (isLater ? null : state.note?.installId)}) : answers,
    sources,
    backup: answers.source === 'file' ? state.backup : null}
}

const hasSettingsBack = ({state: {sources, note}, mac}) =>
  areSettingsBack({sources: sources?.list, unfinished: note}) && sameMac(sources.mac, mac)

const installIdOf = ({state: {sources}, mac, answers}) => sources && sameMac(sources.mac, mac)
  ? sources.chosenId ?? chosenInstall({sources: sources.list, source: answers?.source})?.id ?? null : null

const withoutMissingFile = ({state, answers}) => answers?.source === 'file' && !state.backup
  ? {...answers, source: 'fresh'} : answers

const stillThere = ({answers, sources, chosenId, isBack}) => {
  const isSame = ({id, key}) => chosenId ? id === chosenId : key === answers.source
  const install = installsIn(sources).find(isSame)
  const source = isBack ? 'fresh'
    : isInstallKey(answers.source) ? install?.key ?? 'fresh' : answers.source
  return answersFor({sources, source, ticks: onlyAgreed(answers)})
}

const installWith = async ({core, ui, state, host, mac, chosen}) => {
  const result = await core.install({host, mac, ui, options: {...installOptions(), chosen,
    ...(mac && state.stickAllowedOn === mac && {ignorePhoenixStick: true})}})
  if (result?.cancelled) return result
  return installedView({...result, autoPicks: ui.autoPicks()})
}

const setUpDrive = async ({core, ui, state, host, mac, typed}) => {
  const {drive} = state
  if (!drive || !mac || drive.mac !== mac) {
    throw withAdvice(new Error('The hard drive was not checked yet.'),
      'Search for the box again and choose it.')
  }
  state.drive = null
  return core.setUpDriveInBox({host, mac, ui, drive, typed})
}

const uninstallBox = async ({core, ui, host, startedAt, mac, keep, appVersion, isStopped}) => {
  await requireNotNewer({core, host, appVersion})
  const requested = await core.uninstall({host, mac, ui, options: keepOptions({keep}),
    connect: (access) => core.connectToBox({...access, ui})})
    .catch((error) => lostWith(error, {mac, level: keep ? 'a' : 'b'}))
  if (requested.cancelled) return requested
  if (requested.finished) return endOfFinish({core, ui, requested, host, mac, isStopped})
  return followToTheEnd({core, ui, mac: requested.mac ?? mac, level: requested.level,
    hosts: [host, startedAt], isStopped})
}

const requireNotNewer = async ({core, host, appVersion}) => {
  const found = await core.probeHost({host, timeoutMs: PROBE_MS}).catch(() => null)
  if (!isNewerThanApp({found, appVersion})) return
  if (isAnotherVersion({version: found.version, newest: await core.newestRelease()})) return
  throw withAdvice(new Error('This box has a newer Freetvbox. Nothing was changed.'),
    'Download the newest installer to uninstall it.')
}

const LEVEL_OPTIONS = {a: {keepRecordings: true}, b: {deleteRecordings: true},
  c: {serviceMode: true}}

const finishUninstall = async ({core, ui, host, mac, level, isStopped}) => {
  const finished = await core.uninstall({host, mac, ui,
    options: {finish: true, askToFinish: !level, ...LEVEL_OPTIONS[level]},
    connect: (access) => core.connectToBox({...access, ui})})
    .catch((error) => lostWith(error, {mac, level}))
  if (finished.cancelled) return finished
  return endOfFinish({core, ui, requested: finished, host, mac, isStopped})
}

const endOfFinish = ({core, ui, requested, host, mac, isStopped}) => {
  const {level, finished = false} = requested
  if (level === 'c') return {outcome: finished ? 'service-mode' : 'silent', level}
  return followToTheEnd({core, ui, mac: requested.mac ?? mac, level, hosts: [host],
    isSetToFetch: finished, filesStay: requested.filesStay ?? null, isStopped})
}

const lostWith = (error, facts) => {
  if (codeOf(error) !== UNINSTALL_LOST) throw error
  return facts
}

const followBox = ({core, ui, host, mac, level, checkAgain, isStopped}) => followToTheEnd({core, ui, mac,
  level, hosts: [host], wasAway: Boolean(checkAgain), isStopped,
  noReplyMs: checkAgain ? CHECK_AGAIN_MS : NO_REPLY_MS})

const followToTheEnd = async ({core, ui, mac, level, filesStay = null, ...access}) => {
  if (!mac) return {outcome: 'silent', level}
  ui.enter(access.isSetToFetch ? FETCH_LABEL : FOLLOW_LABEL)
  const {proof, ...seen} = await core.followUninstall({...access, mac, onDetail: ui.detail,
    onStage: () => ui.enter(FETCH_LABEL)})
  if (seen.outcome === 'freetvbox') throw stillInstalled()
  if (seen.outcome !== 'fetch') {
    const isWaitStopped = seen.outcome === 'silent' && Boolean(access.isStopped?.())
    return {level, ...seen, ...(isWaitStopped && {isWaitStopped}),
      ...(seen.reason && {reason: markExact(seen.reason)})}
  }
  const computer = await core.cleanUpComputer({mac, proof})
    .catch(() => ({loginDeleted: false, artDeleted: false, settingsKept: false}))
  return {...seen, level, computer, filesStay: filesStay ?? seen.filesStay ?? null}
}

const stillInstalled = () => withAdvice(new Error('Freetvbox started again, so it is still on ' +
  'the box.'), 'Wait until the TV shows the Freetvbox menu, then click Try again.')

const bringIn = async ({core, ui, state, host, mac, answers, isCarryingOn}) => {
  const chosen = chosenFor({state, mac, answers, isLater: true, isCarryingOn})
  const {across} = await core.bringInOnBox({host, mac, ui, chosen})
  state.sources = null
  return {across: cameBackOf({across}), autoPicks: ui.autoPicks()}
}

const clearFetch = async ({core, ui, host, mac, typed}) => {
  const {recordings = 0, bytes = 0, staysBytes, freeKb} = await core.clearFetchOnBox({host, mac, ui, typed: typed ?? ''})
  return {recordings, freed: spaceWords(bytes), free: spaceWords(freeKb * 1024),
    stays: otherFetchLine({staysBytes})}
}

const UPDATE_TASK = {plan: installPlan, work: updateBox, picksAlone: true}

const TASKS = {
  drive: {plan: drivePlan, work: setUpDrive},
  'erase-drive': {plan: erasePlan, work: setUpDrive},
  install: {...UPDATE_TASK, work: installBox},
  update: UPDATE_TASK,
  repair: UPDATE_TASK,
  'bring-in': {plan: bringInPlan, work: bringIn, picksAlone: true},
  'clear-fetch': {plan: clearFetchPlan, work: clearFetch},
  uninstall: {plan: uninstallPlan, work: uninstallBox},
  finish: {plan: finishPlan, work: finishUninstall, staysPut: true},
  follow: {plan: followPlan, work: followBox, staysPut: true}
}

export const ACTIONS = Object.keys(TASKS)

const BACK_TO_FETCH = 'back-to-fetch'

const BACK_TO_FETCH_QUESTION = {kind: 'confirm', title: 'Go back to the Fetch software?',
  detail: 'The box restarts and starts the Fetch software. Your Fetch recordings stay on it.',
  yesLabel: 'Go back to Fetch', noLabel: 'Stay here'}

const backupGone = (file) => withAdvice(
  new Error(`The backup file from last time can't be read: \`${path.basename(file)}\`.`),
  `Put it back in \`${path.dirname(file)}\`, then click Try again.`)

const codeOf = (error) => error?.code ?? error?.cause?.code

export const compareVersions = (a, b) => {
  const parts = (version) => String(version ?? '0').split('.').map((part) => Number(part) || 0)
  const [left, right] = [parts(a), parts(b)]
  for (let index = 0; index < Math.max(left.length, right.length); index++) {
    const difference = (left[index] ?? 0) - (right[index] ?? 0)
    if (difference) return Math.sign(difference)
  }
  return 0
}

const INSTALLS = ['install', 'update', 'repair']

const LOCKED = 'locked'
const UNINSTALLING = [UNFINISHED, LOCKED]
const FREETVBOX_LOGIN = /\bfreetvbox(-[0-9a-f]{4})? login:/i

const kindOf = ({kind, locked, banner}) =>
  locked && FREETVBOX_LOGIN.test(banner ?? '') ? LOCKED : kind

const isNewerThanApp = ({found, appVersion}) => Boolean(found?.version) &&
  compareVersions(found.version, appVersion) > 0

export const boxView = ({found, appVersion, newest = null}) => ({
  host: found.host,
  kind: kindOf(found),
  mac: found.mac ?? null,
  version: found.version ?? null,
  network: found.addresses?.find((entry) => entry.host === found.host)?.network ?? 'Ethernet',
  action: actionFor({found, appVersion, newest}),
  uninstall: found.uninstall ?? null,
  ...(isInstalledFork({found, newest}) && {isAnotherVersion: true}),
  ...(found.isSilent && {isSilent: true}),
  ...(found.isOther && {isOther: true}),
  ...(found.isHung && {isHung: true}),
  level: found.level ?? null,
  ...(found.locked && {installedFrom: found.installedFrom ?? null,
    isUninstallKnown: Boolean(found.isUninstallKnown)})
})

const isInstalledFork = ({found: {kind, version}, newest}) => kind === 'installed' &&
  isAnotherVersion({version, newest})

const actionFor = ({found, appVersion, newest}) => {
  if (kindOf(found) === LOCKED) return LOCKED
  if (found.kind === UNFINISHED) return 'finish'
  if (found.kind !== 'installed') return 'install'
  if (!found.version || isAnotherVersion({version: found.version, newest})) return 'update'
  const order = compareVersions(found.version, appVersion)
  if (order < 0) return 'update'
  return order === 0 ? 'repair' : 'newer'
}

const driveView = ({mac, storage: {drive}}) => ({mac, name: drive.name, isBig: drive.isBig,
  isUnfinished: drive.state === 'unfinished',
  ...(drive.state === 'used' && {erase: {word: eraseWordFor(drive), contents: dataLine(drive),
    warning: eraseWarning(drive), advice: eraseAdvice(drive),
    isDoubtful: isDoubtful(drive), isCut: drive.isCut}})})

export const factsView = (facts) => ({
  model: `Fetch Mighty (${facts.identity?.model ?? facts.model ?? 'unknown'})`,
  factoryVersion: facts.identity?.factoryVersion ?? 'unknown',
  tested: facts.assessment?.decision?.verdict === 'install',
  trial: facts.assessment?.decision?.verdict === 'install-trial',
  mac: facts.mac,
  tuners: facts.tuners,
  freeGb: Math.round(facts.storage?.freeGb ?? 0),
  sizeGb: Math.round(facts.storage?.sizeGb ?? 0),
  oldRecordings: facts.storage?.oldRecordings ?? 0,
  phoenixNotice: phoenixNotice(facts.phoenix),
  canGoBack: facts.canGoBackToFetch === true
})

export const installedView = (result) => {
  const everyday = result.wifiAddress || result.address
  return {
    address: result.address,
    wifiAddress: result.wifiAddress ?? null,
    webApp: `http://${everyday}/`,
    remoteLearnt: result.remoteLearnt !== false,
    welcomeWaits: result.welcomeWaits === true,
    channels: result.summary?.channels ?? 0,
    isWithoutTv: result.isWithoutTv === true,
    withoutTv: withoutTvLines(result),
    across: cameBackOf({across: result.across, channels: result.summary?.channels ?? 0}),
    weakNotice: [weakChannelsNotice(result.summary?.weakGroups),
      faintChannelsNotice(result.summary?.faintGroups)].filter(Boolean).join(' '),
    packagesNotice: packagesNotice(result.summary?.alpine),
    mac: result.mac,
    autoPicks: result.autoPicks ?? []
  }
}

const installOptions = () =>
  regionForTimeZone() === 'unknown' ? {region: 'au'} : {}

const keepOptions = ({keep}) => keep ? {keepRecordings: true} : {deleteRecordings: true}

const resolveHost = async ({core, host, mac}) => {
  const found = await core.probeHost({host, timeoutMs: PROBE_MS}).catch(() => null)
  if (!mac || (found && (!found.mac || sameMac(found.mac, mac)))) return host
  const again = await core.findBoxAgain({mac, addresses: [host], seconds: FIND_AGAIN_SECONDS})
    .catch(() => null)
  if (!again && found) throw anotherBox()
  return again ?? host
}

const resultLines = (last) => [
  ...(last?.webApp ? [`Web app: ${last.webApp}`] : []),
  ...(last?.ui.autoPicks() ?? []).map(({label, picked}) =>
    `Picked without a question: ${label}: ${picked}`)]
