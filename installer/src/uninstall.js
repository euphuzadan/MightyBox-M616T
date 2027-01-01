import * as box from './box.js'
import {installerComputerWords, readInstallerComputer} from './computer-name.js'
import {connectToBox} from './install.js'
import {copyFiles} from './fast-copy.js'
import {loadPayload, receiverOf, goodBootCopyCommand, cleanRebootCommand} from './payload.js'
import {loadBoxState, saveBoxState} from './state.js'
import {CONNECTION_FAILED} from './ssh.js'
import {requireSameBox} from './same-box.js'
import {requireNoStick, stickInBox} from './phoenix-dvr.js'
import {withAdvice} from './ui.js'
import {filesStay, fewFilesLeft, returnPlan} from './fetch-return.js'
import {hasOurTokens, isOriginalOf, skipsMemorySetting} from './memconfig.js'
import {phaseToShow, readUninstallState, UNINSTALL_PHASES} from './uninstall-state.js'
import {saveComputerCopy, dropStaleCopies, keptIdsOnBox, KEPT_DIR} from './kept.js'

export const UNINSTALL_SCRIPT = `${box.INSTALL_DIR}/uninstall.sh`
export const DRY_RUN_SCRIPT = '/tmp/freetvbox-uninstall-dry-run.sh'
export const SCREEN_COPY = `${box.INSTALL_DIR}/uninstall-screen`
export const BOOT_TOKEN = 'uninstall_boot'
export const SCREEN_SPARE_KB = 64

export const KEEP_QUESTION = 'Keep your Freetvbox recordings and settings?'
const RECORDINGS_WORDS = {a: 'keeps your Freetvbox recordings',
  b: 'deletes your Freetvbox recordings', c: 'keeps your Freetvbox recordings and ends in ' +
    'Service Mode'}
export const finishQuestion = (level) => 'The last uninstall on this box did not finish. It ' +
  `${RECORDINGS_WORDS[level]}. Finish it now?`
export const PUT_BACK_QUESTION = 'The box has no usable copy of the Fetch start-up setting. ' +
  'This computer has one that matches. Copy it to the box?'
const HANDED_OVER = 'handed over'
export const UNINSTALL_LOST = 'uninstall-lost'
export const NOT_RESTARTED = 'uninstall-not-restarted'
const NOTHING_DELETED = 'Nothing was deleted.'
const NOTHING_MORE_DELETED = 'Nothing was deleted by this run. Run this command again to go on.'
export const LOOK_AT_THE_TV = 'Look at the TV. If it shows "Uninstalling Freetvbox", leave the box on. ' +
  'If it shows Freetvbox after 10 minutes, run this command again.'
const SWITCH_OFF_AND_ON = 'Switch the box off and on at the wall.'

export const levelOf = ({keepRecordings = false, serviceMode = false,
  deleteRecordings = false} = {}) => {
  if (deleteRecordings && (keepRecordings || serviceMode)) {
    throw withAdvice(new Error('--delete-recordings can\'t go with --keep-recordings or ' +
      '--service-mode.'), 'Choose one.')
  }
  if (serviceMode) return 'c'
  if (keepRecordings) return 'a'
  return deleteRecordings ? 'b' : null
}

export const levelOfAnswer = (answer) => {
  if (/^k(eep)?$/i.test(answer || '')) return 'a'
  if (/^d(elete)?$/i.test(answer || '')) return 'b'
  return null
}

export const planIdIn = (text) => /^plan_id=(\d{14})$/m.exec(String(text))?.[1] || null

export const parseSummary = (text) => Object.fromEntries(String(text).split('\n')
  .map((line) => /^([a-z_]+)=(\d+)$/.exec(line.trim()))
  .filter(Boolean)
  .map(([, key, value]) => [key, Number(value)]))

export const refusalIn = (text) => /^(?:REFUSED |blocked=)(.*)$/m.exec(String(text))?.[1] || null

export const uninstall = async ({host, mac: expected = null, ui, options = {}, connect = connectToBox,
  readPayload = loadPayload, loadState = loadBoxState, saveState = rememberRequest,
  saveCopy = saveComputerCopy, dropCopies = dropStaleCopies, onStart = () => {},
  onLevel = () => {}}) => {
  requireAnswers({ui, options})
  if (options.cancel) return cancel({host, ui, connect, dropCopies})
  const chosen = levelOf(options)
  const payload = await readPayload()
  const shell = await reachBox({host, ui, connect})
  try {
    const state = await readUninstallState({shell})
    requireSameBox({expected, mac: state.mac})
    if (options.dryRun && state.phase === UNINSTALL_PHASES.none) {
      return await dryRun({shell, ui, payload, level: chosen || 'b'})
    }
    if (options.dryRun) return showUnfinished({ui, state})
    if (state.phase !== UNINSTALL_PHASES.running) await requireNoStick({shell, stop: stickInBox})
    const facts = await box.describeBox(shell)
    const isRunHere = skipsMemorySetting(facts.cmdline)
    if (options.finish || state.phase !== UNINSTALL_PHASES.none) {
      return await finish({shell, ui, payload, state, loadState, chosen, onStart, onLevel, isRunHere,
        asked: options.finish && !options.askToFinish})
    }
    requireSameBox({expected, mac: facts.mac})
    if (!facts.installed) throw notInstalled()
    await prepareBootSetting({shell, ui, mac: facts.mac, loadState, isRunHere})
    if (isRunHere) await prepareToRunHere({shell})
    const level = chosen || await askComingBack({ui})
    onLevel(level)
    return await requestUninstall({host, mac: facts.mac, shell, ui, payload, level, saveState,
      saveCopy, dropCopies, onStart, isRunHere})
  } catch (error) {
    throw error.code === 'no-answer' ? withAdvice(error, NOTHING_MORE_DELETED) : error
  } finally {
    shell.close?.()
  }
}

export const requireAnswers = ({ui, options}) => {
  if (options.dryRun || options.cancel || options.finish || ui.canAnswer?.() !== false) return
  throw withAdvice(new Error('The uninstall needs an answer, and there is no terminal window ' +
    'to ask in. Nothing was changed.'), 'Run it in a terminal window, or add the box ' +
    'address and --yes.')
}

const reachBox = ({host, ui, connect}) => ui.step(`Connect to the box at ${host}`,
  () => connect({host, ui}).catch((error) => {
    if (error.code !== 'connect') throw error
    throw withAdvice(new Error(`No Freetvbox box answered at ${host}.`),
      'Check that the box is on, that the address is right, and that this computer is on the ' +
      'same network. If the TV shows "Uninstall stopped", plug a network cable into the box. ' +
      'If the TV shows the Fetch software, Freetvbox is already gone.')
  }))

const notInstalled = () => withAdvice(new Error('Freetvbox is not installed on this box.'),
  'Nothing was changed.')

export const prepareToRunHere = async ({shell}) => {
  await shell.run(box.mountDriveCommand())
  await shell.run(setClockCommand({seconds: Math.floor(Date.now() / 1000)}))
}

export const setClockCommand = ({seconds}) =>
  `[ "$(date +%s)" -ge ${EARLIEST_CLOCK} ] || ` +
    `date -u -s "${new Date(seconds * 1000).toISOString().slice(0, 19).replace('T', ' ')}" > /dev/null 2>&1`

const scriptCommand = ({script = UNINSTALL_SCRIPT, isRunHere = false} = {}) =>
  `${isRunHere ? 'UNINSTALL_NEVER_STARTS=1 ' : ''}sh ${script}`

const EARLIEST_CLOCK = 1577836800

const prepareBootSetting = async ({shell, ui, mac, loadState, isRunHere}) => {
  const current = await currentBootSettings({shell})
  if (!current && isRunHere) throw filesStay()
  if (isRunHere && await hasOnlyFolder({shell})) throw fewFilesLeft()
  if (!current) return
  if (!await bootSettingUsable({shell, current})) {
    await putBackBootSetting({shell, ui, mac, current, loadState})
  }
  if (isRunHere || current.some((value) => hasOurTokens(value))) return
  throw withAdvice(new Error('This box does not start Freetvbox, so the uninstall can\'t run ' +
    'when it restarts.'), `${NOTHING_DELETED} Run "freetvbox install" from this computer to ` +
    'repair Freetvbox, then uninstall it.')
}

const hasOnlyFolder = async ({shell}) =>
  (await returnPlan({shell, found: await box.describeBox(shell)})).work === 'folder'

const currentBootSettings = async ({shell}) => {
  const {copies} = await box.readEnvironment(shell)
  const current = copies.map((copy) => copy.MEMCONFIG)
  return current.every(Boolean) ? current : null
}

const bootSettingUsable = async ({shell, current}) => {
  const {output} = await shell.run(`cat ${box.INSTALL_DIR}/memconfig.original 2>/dev/null`)
  return isOriginalOf({original: output.trim(), current})
}

const putBackBootSetting = async ({shell, ui, mac, current, loadState}) => {
  const original = (await loadState(mac))?.originalMemconfig
  if (!isOriginalOf({original, current})) {
    const computer = installerComputerWords(await readInstallerComputer({shell}).catch(() => null))
    throw withAdvice(new Error('The saved Fetch start-up setting on the box is missing or ' +
      'damaged, and this computer has no copy that matches.'), `Run this command on ${computer} on the box.`)
  }
  if (!await ui.confirm(PUT_BACK_QUESTION)) {
    throw withAdvice(new Error('The uninstall can\'t go on without the Fetch start-up setting.'),
      'Nothing was changed.')
  }
  await ui.step('Copy the Fetch start-up setting to the box', () => shell.upload({
    data: Buffer.from(original), path: `${box.INSTALL_DIR}/memconfig.original`}))
}

const dryRun = async ({shell, ui, payload, level}) => {
  await shell.upload({data: payload.home['uninstall.sh'], path: DRY_RUN_SCRIPT, mode: '755'})
  const isRunHere = skipsMemorySetting((await box.describeBox(shell)).cmdline)
  const script = scriptCommand({script: DRY_RUN_SCRIPT, isRunHere})
  const {code, output} = await shell.run(`${script} plan ${level} 2>&1; ` +
    `rm -f ${DRY_RUN_SCRIPT}`, {timeoutMs: 600000})
  if (code !== 0) throw incompleteAnswer()
  ui.line(output)
  return {dryRun: true, output}
}

const incompleteAnswer = () => withAdvice(new Error('The answer of the box did not arrive ' +
  'complete.'), `${NOTHING_DELETED} Run this command again.`)

const levelNeeded = () => withAdvice(new Error('The installer needs to know whether to keep Freetvbox recordings ' +
      'and settings.'), 'Add --keep-recordings to keep them, or --delete-recordings to delete them.')

const askComingBack = async ({ui}) => {
  if (!ui.interactive?.()) throw levelNeeded()
  ui.title(KEEP_QUESTION)
  ui.info('Keep them if you might use Freetvbox again.')
  ui.info('k  Keep them on the box\'s hard drive, ready for a reinstall.')
  ui.info('d  Delete them for good.')
  for (;;) {
    const level = levelOfAnswer(await ui.ask('Type k or d: '))
    if (level) return level
  }
}

export const readSummary = async ({shell, payload, level, isRunHere}) => {
  await shell.upload({data: payload.home['uninstall.sh'], path: DRY_RUN_SCRIPT, mode: '755'})
  const {code, output} = await shell.run(`${scriptCommand({script: DRY_RUN_SCRIPT, isRunHere})} ` +
    `summary ${level} 2>&1; rm -f ${DRY_RUN_SCRIPT}`, {timeoutMs: 300000})
  const blocked = refusalIn(output)
  if (blocked) throw withAdvice(new Error(blocked), NOTHING_DELETED)
  const summary = parseSummary(output)
  if (code !== 0 || SUMMARY_COUNTS.some((name) => summary[name] === undefined)) {
    throw incompleteAnswer()
  }
  return summary
}

const requestUninstall = async ({host, mac, shell, ui, payload, level, saveState, saveCopy,
  dropCopies, onStart, isRunHere}) => {
  const summary = await ui.step('Read what the uninstall would do',
    () => readSummary({shell, payload, level, isRunHere}))
  showFacts({ui, host, mac, level, summary, isRunHere})
  const answer = await ui.ask('Type "uninstall" to go on: ')
  if (answer !== 'uninstall' && !(answer === null && await ui.confirm('Uninstall?'))) {
    return {cancelled: true}
  }
  const {keptText, keptIds} = await prepareBox({shell, ui, payload, level, isRunHere}).catch((error) => {
    throw error.advice ? error : withAdvice(error, `${NOTHING_DELETED} Run this command again.`)
  })
  onStart()
  const {id, restarted} = await ui.step(isRunHere ? 'Start the uninstall'
    : 'Start the uninstall and restart the box', () => sendRequest({shell, level, isRunHere}))
  await saveState({mac, level}).catch(({message}) =>
    ui.warn(`The date of the uninstall could not be saved on this computer (${message}).`))
  await dropCopies(level === 'b' ? {mac, keep: [], includeConfirmed: true} : {mac, keep: keptIds})
    .catch(({message}) => ui.warn(`An old settings copy stays on this computer (${message}).`))
  const keptCopy = keptText && await saveCopy({mac, id, text: keptText})
    .catch((error) => {
      ui.warn(`The settings copy could not be saved on this computer (${error.message}).`)
      return null
    })
  if (!restarted) {
    throw withAdvice(withCode(new Error('The uninstall is ready, but the box did not restart.'),
      NOT_RESTARTED),
      `${SWITCH_OFF_AND_ON} Do it within 10 minutes, or the box cancels the uninstall.`)
  }
  if (!isRunHere) return {mac, level, keptCopy}
  return {...await runSteps({shell, ui, isRunHere, state: {mac, level, phase: UNINSTALL_PHASES.waiting}}),
    keptCopy}
}

const prepareBox = async ({shell, ui, payload, level, isRunHere}) => {
  await ui.step('Copy the uninstall start-up files to the box',
    () => uploadBootFiles({shell, payload}))
  const keeps = level !== 'b'
  const keptText = keeps
    ? await ui.step('Read the settings to keep', () => readKeptSettings({shell}))
    : null
  const keptIds = keeps ? await keptIdsOnBox({shell}) : []
  if (!isRunHere) {
    await copyScreen({shell, ui, program: payload.data.freetvboxd, receiver: receiverOf(payload)})
  }
  return {keptText, keptIds}
}

const SUMMARY_COUNTS = ['fetch_recordings', 'set_aside', 'freetvbox_recordings',
  'freetvbox_bytes', 'kept_recordings']

export const sendRequest = async ({shell, level, isRunHere = false}) => {
  const request = `${scriptCommand({isRunHere})} request ${level} 2>&1`
  const answer = await shell.run(isRunHere ? request
    : `${request} && ${cleanRebootCommand({installDir: box.INSTALL_DIR})}`, {timeoutMs: 300000})
    .catch((error) => ({code: CONNECTION_FAILED, output: '', error}))
  const {code, output} = answer
  const refusal = refusalIn(output)
  if (refusal) {
    await shell.run(`rm -f ${SCREEN_COPY}`).catch(() => {})
    throw withAdvice(new Error(refusal), `${NOTHING_DELETED} Freetvbox stays installed.`)
  }
  const id = planIdIn(output)
  const lost = code === CONNECTION_FAILED
  if (code === 0 || id) return {id, restarted: code === 0 || lost}
  if (lost) {
    throw withAdvice(withCode(new Error('The connection dropped as the uninstall started.'),
      UNINSTALL_LOST), LOOK_AT_THE_TV)
  }
  throw withAdvice(new Error('The box did not confirm that the uninstall started ' +
    `(${output.split('\n').pop()}).`), LOOK_AT_THE_TV)
}

const withCode = (error, code) => Object.assign(error, {code})

const readKeptSettings = async ({shell}) => {
  const {code, output} = await shell.run(`sh ${UNINSTALL_SCRIPT} export -`, {timeoutMs: 120000})
  if (code !== 0) throw new Error('The settings to keep could not be read.')
  return output
}

const rememberRequest = async ({mac, level}) => {
  const state = await loadBoxState(mac) || {}
  await saveBoxState({mac, state: {...state, uninstallRequested: new Date().toISOString(),
    uninstallLevel: level}})
}

const copyScreen = async ({shell, ui, program, receiver}) => {
  const {output} = await shell.run(`df -P -k ${box.INSTALL_DIR} | awk 'NR > 1 { print $4 }'`)
  const freeKb = Number(output.trim().split('\n').pop())
  if (!screenFits({freeKb, bytes: program.length})) {
    ui.warn('The box has too little space for the progress screen; the TV shows no progress.')
    return
  }
  await copyFiles({shell, ui, receiver, files: [{data: program, path: SCREEN_COPY, mode: '755'}]})
    .catch(() => ui.warn('The progress screen could not be copied; the TV shows no progress.'))
}

export const screenFits = ({freeKb, bytes}) =>
  Number.isFinite(freeKb) && bytes > 0 && freeKb * 1024 >= 2 * bytes + SCREEN_SPARE_KB * 1024

const cancel = async ({host, ui, connect, dropCopies}) => {
  const shell = await reachBox({host, ui, connect})
  try {
    const {code, output} = await shell.run(`sh ${UNINSTALL_SCRIPT} cancel 2>&1`)
    if (code !== 0) {
      const refusal = refusalIn(output)
      if (!refusal) {
        throw withAdvice(new Error('The box did not confirm that the uninstall was cancelled.'),
          LOOK_AT_THE_TV)
      }
      throw withAdvice(new Error(refusal),
        `The uninstall has started. Run "freetvbox uninstall ${host} --finish" to finish it.`)
    }
    const {mac} = await box.describeBox(shell)
    const keep = await keptIdsOnBox({shell}).catch(() => null)
    if (keep) await dropCopies({mac, keep})
    return {cancelledRequest: true}
  } finally {
    shell.close?.()
  }
}

export const endInFetch = async ({shell}) => {
  const {code, output} = await shell.run(`${scriptCommand({isRunHere: true})} back-to-fetch 2>&1`)
  if (code === 0) return
  throw withAdvice(new Error(refusalIn(output) ?? 'The box didn\'t confirm that it goes back to Fetch.'),
    NOTHING_MORE_DELETED)
}

const uploadScript = async ({shell, payload}) => {
  await shell.upload({data: payload.home['uninstall.sh'], path: UNINSTALL_SCRIPT, mode: '755'})
  const {code} = await shell.run(`sh -n ${UNINSTALL_SCRIPT}`)
  if (code !== 0) throw new Error('The uninstall script does not parse on the box.')
}

export const uploadBootFiles = async ({shell, payload}) => {
  await uploadScript({shell, payload})
  const {code: ready} = await shell.run(`grep -q ${BOOT_TOKEN} ${box.INSTALL_DIR}/boot.sh && ` +
    `grep -q ${BOOT_TOKEN} ${box.INSTALL_DIR}/boot.sh.good`)
  if (ready === 0) return
  await shell.upload({data: payload.home['boot.sh'], path: `${box.INSTALL_DIR}/boot.sh`, mode: '755'})
  const {code} = await shell.run(goodBootCopyCommand({installDir: box.INSTALL_DIR}))
  if (code !== 0) throw new Error('The new boot files do not parse on the box.')
}

const showFacts = ({ui, host, mac, level, summary, isRunHere}) => {
  ui.title('Uninstall Freetvbox')
  ui.table([
    ['Box', `${host}, MAC address ${mac}`],
    ['Fetch recordings', `${summary.fetch_recordings} go back to the Fetch folder`],
    ['Set aside', `${summary.set_aside} with no Fetch link stay in PVR/fetch-originals`],
    ...(level === 'b' ? deletedRows(summary) : keptRows(summary)),
    ['Ends in', level === 'c' ? 'Service Mode, ready for "freetvbox install"' : 'the Fetch software'],
  ])
  ui.line()
  ui.info(isRunHere ? 'The uninstall takes about 5 minutes. Then the box restarts.'
    : 'The box restarts, runs the uninstall for about 5 minutes, and restarts again.')
  if (level !== 'c') {
    ui.info('The Fetch software needs a Fetch subscription. A cancelled box can stay ' +
      'cancelled.')
  }
  ui.line()
}

const keptRows = (summary) => [
  ['Kept on the hard drive', `${summary.freetvbox_recordings} Freetvbox recordings and the ` +
    `settings, ${gigabytes(summary.freetvbox_bytes)} GB, in ${KEPT_DIR}`],
  ['Kept settings', 'settings, favourites, reminders, Watchlist, series recordings, learnt remote ' +
    'keys, game saves, Wi-Fi network name'],
  ['Deleted', 'paired phones and computers, the Away from home sign-in, the Bluetooth remote ' +
    'pairing, the Wi-Fi password, developer keys'],
  ['On this computer', 'a copy of the settings, in ~/.config/freetvbox'],
]

const deletedRows = (summary) => [
  ['Freetvbox recordings', `${summary.freetvbox_recordings} deleted`],
  ...(summary.kept_recordings ? [['Kept by an earlier uninstall',
    `${summary.kept_recordings} recordings in ${KEPT_DIR}, deleted`]] : []),
  ['Also deleted', 'settings, favourites, Watchlist, paired phones, developer keys, Wi-Fi details'],
]

const gigabytes = (bytes) => (bytes / 1e9).toFixed(1)

const showUnfinished = ({ui, state}) => {
  ui.info(phaseToShow(state) === UNINSTALL_PHASES.waiting
    ? `An uninstall is waiting for this box to restart. It ${RECORDINGS_WORDS[state.level]}.`
    : 'An uninstall has started on this box and has not finished. It ' +
      `${RECORDINGS_WORDS[state.level]}. Without --dry-run, this command offers to finish it.`)
  return {dryRun: true}
}

const finish = async ({shell, ui, payload, state, loadState, chosen, onStart, onLevel, asked, isRunHere}) => {
  if (!isRunHere || state.phase !== UNINSTALL_PHASES.waiting) requireStopped(state)
  requireSameChoice({state, chosen})
  onLevel(state.level)
  if (!asked && !chosen && !ui.interactive?.()) throw levelNeeded()
  if (!asked && !await ui.confirm(finishQuestion(state.level))) return {cancelled: true}
  const current = await currentBootSettings({shell})
  if (current && !await bootSettingUsable({shell, current})) {
    await putBackBootSetting({shell, ui, mac: state.mac, current, loadState})
  }
  await shell.run(box.mountDriveCommand())
  await uploadScript({shell, payload})
  onStart()
  return runSteps({shell, ui, state, isRunHere})
}

export const runSteps = async ({shell, ui, state, isRunHere = false, onStage = stageTeller(ui)}) => {
  const verb = state.phase === UNINSTALL_PHASES.waiting ? 'run' : 'run --finish'
  const {code, output} = await ui.step('Run the remaining uninstall steps', () =>
    startAndFollow({shell, command: `${scriptCommand({isRunHere})} ${verb}`, onStage}))
  if (code === CONNECTION_FAILED) {
    throw withAdvice(withCode(new Error('The connection dropped while the box ran the uninstall.'),
      UNINSTALL_LOST),
      `Look at the TV. If it shows ${state.level === 'c' ? 'the Service Mode screen' : 'the Fetch software'}, ` +
      'the uninstall is done. If nothing changes for 10 minutes, switch the box off and on at the wall, then run this command again.')
  }
  if (code === NOT_STARTED) {
    throw withAdvice(new Error(`The uninstall didn't start on the box (${output || 'no reason given'}).`),
      NOTHING_MORE_DELETED)
  }
  if (code === STILL_RUNS) throw stillRuns()
  if (code !== 0) {
    throw withAdvice(new Error(`The uninstall stopped: ${stopReasonIn(output)}`),
      isRunHere && LEAVES_FILES.test(output) ? TRY_AGAIN_HERE
        : 'Run this command again. If it stops again, start a discussion on GitHub and say what the TV shows.')
  }
  return {finished: true, level: state.level, mac: state.mac,
    filesStay: output.split('\n').some((line) => line.trim() === HANDED_OVER)}
}

const LEAVES_FILES = /^UNINSTALL_FAILED step=(check|fetch|keep|delete|trim|splash) /m
const TRY_AGAIN_HERE = 'Run this command again. After the third stop, the box leaves the files that it ' +
  'can\'t remove on the hard drive and goes on.'

export const stageTeller = (ui) => {
  let last = null
  return (stage) => {
    if (stage === last) return
    last = stage
    const tell = ui.detail ?? ui.info
    tell?.(stage)
  }
}

export const startAndFollow = async ({shell, command, onStage, limitMs = RUN_LIMIT_MS}) => {
  const ask = (text) => shell.run(text, {timeoutMs: FOLLOW_MS})
    .catch(({message}) => ({code: CONNECTION_FAILED, output: message}))
  const started = await ask(startRunCommand(command))
  if (started.code !== 0) return started
  const deadline = Date.now() + limitMs
  for (;;) {
    const {code, output} = await ask(followRunCommand())
    if (code === CONNECTION_FAILED) return {code, output}
    const lines = output.split('\n').map((line) => line.trim())
    const said = lines.filter((line) => !line.startsWith('RUN_')).join('\n')
    const ended = valueIn({lines, mark: 'RUN_ENDED'})
    if (ended !== null) return {code: Number(ended), output: said}
    if (valueIn({lines, mark: 'RUN_PID'}) === null && lines.includes('RUN_GONE')) {
      return {code: NOT_STARTED, output: said}
    }
    if (lines.includes('RUN_GONE')) return {code: 1, output: `${said}\nthe box stopped part way`}
    const stage = valueIn({lines, mark: 'RUN_STAGE'})
    if (stage) onStage(stage)
    if (Date.now() >= deadline) return {code: STILL_RUNS, output: said}
  }
}

const startRunCommand = (command) => `rm -f ${RUN_LOG}; setsid sh -c 'echo "RUN_PID $$"; ` +
  'UNINSTALL_NO_RETRY=1 UNINSTALL_FOLLOWED=1 ' +
  `${command}; echo "RUN_ENDED $?"' < /dev/null > ${RUN_LOG} 2>&1 & ` +
  `n=0; while [ ! -s ${RUN_LOG} ] && [ $n -lt ${START_SECONDS} ]; do ${TICK}; n=$((n+1)); done; ` +
  `[ -s ${RUN_LOG} ]`

export const followRunCommand = () => `n=0; while [ $n -lt ${FOLLOW_SECONDS} ] && ` +
  `! grep -q "^RUN_ENDED " ${RUN_LOG}; do ${TICK}; n=$((n+1)); done; ` +
  `pid=$(sed -n "s/^RUN_PID //p" ${RUN_LOG}); { [ -n "$pid" ] && kill -0 $pid 2>/dev/null; } || ` +
  '{ for file in /proc/[0-9]*/cmdline; do tr "\\000" " " < $file; echo; done 2>/dev/null | ' +
  'grep -q "freetvbox/uninstall[.]sh"; } || echo RUN_GONE; ' +
  `sed -n "s/^\\(Stage [0-9]* of [0-9]*: [^.]*\\)[.].*/RUN_STAGE \\1/p" ` +
  `${box.INSTALL_DIR}/uninstall/screen 2>/dev/null; cat ${RUN_LOG}`

const RUN_LOG = '/tmp/freetvbox-uninstall-run.log'
const TICK = 'sleep ${FREETVBOX_TICK:-1}'
const STILL_RUNS = 'still-runs'
const NOT_STARTED = 'not-started'
const START_SECONDS = 40
const FOLLOW_SECONDS = 5
const FOLLOW_MS = 60000
const RUN_LIMIT_MS = 1800000

const valueIn = ({lines, mark}) =>
  lines.find((line) => line.startsWith(`${mark} `))?.slice(mark.length + 1) ?? null

const requireSameChoice = ({state, chosen}) => {
  if (!chosen || chosen === state.level) return
  throw withAdvice(new Error('The unfinished uninstall on this box ' +
    `${RECORDINGS_WORDS[state.level]}, and that is not what you chose. Nothing was changed.`),
  'An uninstall that has started can\'t change. To finish it as it is, run this command again ' +
    'without your choice.')
}

const stillRuns = () => withAdvice(new Error('The uninstall is still running on this box.'),
  'Leave the box on. If the TV shows "Uninstall stopped", run this command again.')

const requireStopped = ({phase, installed, level}) => {
  if (phase === UNINSTALL_PHASES.stopped) return
  if (phase === UNINSTALL_PHASES.running) throw stillRuns()
  if (phase === UNINSTALL_PHASES.waiting) {
    throw withAdvice(new Error('An uninstall is already waiting for the box to restart. It ' +
      `${RECORDINGS_WORDS[level]}.`), `${SWITCH_OFF_AND_ON} The uninstall then runs. To stop ` +
      'it, run this command with --cancel first.')
  }
  if (!installed) throw notInstalled()
  throw withAdvice(new Error('This box has no unfinished uninstall.'),
    'If the box shows the factory test screen, run "freetvbox install" to reinstall.')
}

const stopReasonIn = (output) => /reason=(.+)$/m.exec(output)?.[1] || refusalIn(output) ||
  output.split('\n').filter(Boolean).pop() || 'the box gave no reason'
