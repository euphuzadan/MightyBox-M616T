import {openShell} from './telnet.js'
import {passwordForBox} from './box-login.js'
import * as box from './box.js'
import {stripOurTokens, validateOriginal, hasOurTokens, fallbackAddressOf, skipsMemorySetting, HOOK_PATH}
  from './memconfig.js'
import {loadBoxState, knownBoxes} from './state.js'
import {hasNoMemorySetting, hasUnusedSetting, isSetForFetchWithMemory, settingsChanged}
  from './fetch-return.js'
import {readyToReturn, restartIntoFetch} from './back-to-fetch.js'
import {requireFetchMighty} from './install.js'
import {loadPayload} from './payload.js'
import {STILL_IN_SERVICE_MODE, olderBoxWords} from './older-box-words.js'
import {STICK_MESSAGE, phoenixSigns, requireNoStick} from './phoenix-dvr.js'
import {withAdvice} from './ui.js'

export const RUNLEVELS = {fetch: '1', serviceMode: '4'}
export const DISK_REBOOT_LIMIT = 3
export const UNINSTALL_FAILURE_LIMIT = 3
export const EARLIEST_SAFE_UPTIME = 60
export const LATEST_SAFE_UPTIME = 480
export const HUNG_MOUNT_UPTIME = 120

export const startFetch = async ({host, ui, options = {}, open = openShell,
  readBoxes = knownBoxes, readState = loadBoxState, readPayload = loadPayload,
  onStart = () => {}, onStage,
  timing = {}}) => {
  const {shell, facts} = await ui.step('Connect to the box and wait until it\'s ready for ' +
    'the change', () => reachWaitingBox({host, open, readBoxes, ...timing}))
  try {
    const runlevel = options.serviceMode ? RUNLEVELS.serviceMode : RUNLEVELS.fetch
    const saved = await readState(facts.mac)
    const copies = await readCopies({shell})
    if (await isOlderBox({shell, copies, facts, saved, options}) ||
      await canLeaveUnusedSetting({shell, copies, facts, options})) {
      return await startOlderBox({shell, ui, facts, saved, copies, options, readPayload, onStart, onStage})
    }
    if (hasChangedStart({copies, facts, saved})) throw settingsChanged()
    if (await hasLostSetting({shell, copies, facts, saved, options})) throw installPutsItBack(shell)
    const original = originalOf({copies, onBox: facts.original,
      onComputer: saved?.originalMemconfig})
    await requireNoStick({shell, stop: stickAtDeadDrive})
    showPlan({ui, facts, runlevel})
    if (options.dryRun) return {dryRun: true}
    if (!await ui.confirm('Change the boot settings and restart the box?')) return {cancelled: true}
    onStart({isOlderBox: false})
    await ui.step('Check that the box can save the change', () => prepareForWrite({shell}))
    await ui.step('Put the original boot settings back',
      () => writeBootSettings({shell, original, runlevel, ...timing}))
    await restart({shell})
    return {mac: facts.mac, serviceMode: runlevel === RUNLEVELS.serviceMode}
  } finally {
    shell.close?.()
  }
}

export const showOlderBoxEnd = ({ui}) => {
  ui.info('The box restarts with the Fetch software.')
  ui.info(STILL_IN_SERVICE_MODE)
}

const isOlderBox = async ({shell, copies, facts, saved, options}) => {
  if (!copies.every(hasNoMemorySetting) || facts.original || options.serviceMode) return false
  return !saved?.originalMemconfig || skipsMemorySetting((await box.describeBox(shell)).cmdline)
}

const hasLostSetting = async ({shell, copies, facts, saved, options}) => {
  if (!copies.every(hasNoMemorySetting) || facts.hooked || facts.original || options.serviceMode) return false
  const {cmdline} = await box.describeBox(shell)
  return Boolean(saved?.originalMemconfig && cmdline?.trim()) && !skipsMemorySetting(cmdline)
}

const installPutsItBack = ({host = '<address>'}) => withAdvice(
  new Error('The memory setting (MEMCONFIG) is gone from this box, but this computer has a copy.'),
  `${NOTHING_CHANGED} Run "freetvbox install ${host}". It puts the setting back. To go back to Fetch after ` +
    `that, run "freetvbox uninstall ${host}".`)

const canLeaveUnusedSetting = async ({shell, copies, facts, options}) => {
  if (options.serviceMode || facts.hooked || copies.some(hasNoMemorySetting)) return false
  const found = await box.describeBox(shell)
  return hasUnusedSetting({cmdline: found.cmdline, copies}) && !(await readyToReturn({shell, found})).problem
}

const hasChangedStart = ({copies, facts, saved}) => !facts.hooked &&
  !hasSavedOriginal({facts, saved}) && copies.some(isSetForFetchWithMemory)

const hasSavedOriginal = ({facts, saved}) => Boolean(facts.original || saved?.originalMemconfig)

const startOlderBox = async ({shell, ui, facts, saved, copies, options, readPayload, onStart, onStage}) => {
  const found = await box.describeBox(shell)
  const {values: environment} = await box.readEnvironment(shell)
  await requireFetchMighty({shell, environment, tuners: found.tuners})
  const {problem, hasFiles} = await readyToReturn({shell, found})
  if (problem) throw problem
  await requireNoStick({shell})
  const isPhoenix = Boolean(phoenixSigns({environment})?.startUpSetting)
  const hadSetting = Boolean(saved?.originalMemconfig) && copies.every(hasNoMemorySetting)
  showOlderPlan({ui, facts, words: {hasFiles, isPhoenix, hadSetting}})
  if (options.dryRun) return {dryRun: true}
  if (!await ui.confirm('Go back to the Fetch software and restart the box?')) return {cancelled: true}
  onStart({isOlderBox: true})
  await ui.step('Set the box to start the Fetch software',
    () => restartIntoFetch({shell, mac: facts.mac, ui, readPayload, onStage}))
  return {mac: facts.mac, serviceMode: false, isOlderBox: true}
}

export const boxStateOf = (facts) => {
  if (!facts.hooked) return 'service-mode'
  if (facts.mounted || facts.running) return 'working'
  if (facts.uptime < EARLIEST_SAFE_UPTIME) return 'starting'
  if (facts.uninstalling) {
    return facts.uninstallFailures >= UNINSTALL_FAILURE_LIMIT ? 'ready' : 'uninstalling'
  }
  if (facts.staysOn) return 'ready'
  if (facts.retrying) {
    const restartsAgain = facts.diskReboots < DISK_REBOOT_LIMIT
    return restartsAgain && facts.uptime > LATEST_SAFE_UPTIME ? 'restarting-soon' : 'ready'
  }
  return !facts.reachedData && facts.uptime >= HUNG_MOUNT_UPTIME ? 'ready' : 'starting'
}

export const factsCommand = ({root = ''} = {}) => {
  const home = `${root}${box.INSTALL_DIR}`
  const inLog = (pattern) => `grep -q '${pattern}' ${home}/boot.log 2>/dev/null`
  const flag = (name, check) => `${check} && echo ${name}=1 || echo ${name}=0`
  return [
    `echo mac=$(cat ${root}/sys/class/net/eth0/address 2>/dev/null)`,
    `echo uptime=$(cut -d. -f1 ${root}/proc/uptime)`,
    flag('hooked', `grep -q 'LD_PRELOAD=${HOOK_PATH}' ${root}/proc/cmdline`),
    flag('mounted', `grep -q ' ${box.MOUNT_POINT} ' ${root}/proc/mounts`),
    flag('running', 'pidof freetvboxd >/dev/null 2>&1'),
    flag('retrying', inLog('^DISK .*; retrying every')),
    flag('staysOn', inLog('disk screen stays$')),
    flag('reachedData', inLog('^STAGE data ')),
    flag('uninstalling', `[ -f ${home}/uninstall/requested ]`),
    `echo uninstallFailures=$(cat ${home}/uninstall/failures 2>/dev/null)`,
    `echo diskReboots=$(cat ${home}/disk-reboots 2>/dev/null)`,
    `echo "original=$(cat ${home}/memconfig.original 2>/dev/null)"`,
  ].join('; ')
}

export const parseFacts = (output) => {
  const values = Object.fromEntries(String(output).split('\n')
    .map((line) => /^([a-zA-Z]+)=(.*)$/.exec(line.trim()))
    .filter(Boolean)
    .map(([, name, value]) => [name, value.trim()]))
  const missing = FACT_NAMES.filter((name) => values[name] === undefined)
  if (missing.length || !/^\d+$/.test(values.uptime)) {
    throw withAdvice(new Error('The state of the box could not be read.'), NOTHING_CHANGED)
  }
  const flags = Object.fromEntries(FLAG_NAMES.map((name) => [name, values[name] === '1']))
  return {...flags, mac: values.mac, uptime: Number(values.uptime), original: values.original,
    uninstallFailures: Number(values.uninstallFailures) || 0,
    diskReboots: Number(values.diskReboots) || 0}
}

export const originalOf = ({copies, onBox, onComputer}) => {
  const saved = [onBox, onComputer].filter((value) => value && isOriginal(value))
  if (!saved.length) {
    throw withAdvice(new Error('No saved copy of the original boot setting was found, on the ' +
      'box or on this computer.'),
    `${NOTHING_CHANGED} Use the computer that installed Freetvbox on this box.`)
  }
  const [original] = saved
  const matches = saved.every((value) => value === original) &&
    copies.every((copy) => stripOurTokens(copy.MEMCONFIG || '') === original)
  if (!matches) {
    throw withAdvice(new Error('The boot settings on the box do not match the saved original.'),
      `${NOTHING_CHANGED} Start a discussion on GitHub and say what the TV shows.`)
  }
  if (!box.sameApartFrom({copies, names: ['MEMCONFIG', 'RUNLEVEL']})) {
    throw withAdvice(new Error('The two copies of the box boot settings disagree.'),
      `${NOTHING_CHANGED} Start a discussion on GitHub and say what the TV shows.`)
  }
  return original
}

const NOTHING_CHANGED = 'Nothing was changed.'
const FLAG_NAMES = ['hooked', 'mounted', 'running', 'retrying', 'staysOn', 'reachedData',
  'uninstalling']
const FACT_NAMES = [...FLAG_NAMES, 'mac', 'uptime', 'original', 'uninstallFailures', 'diskReboots']
const WAITING_STATES = new Set(['starting', 'restarting-soon'])
const SETTLED_STATES = new Set(['ready', 'service-mode'])
const DISK_REBOOTS_FILE = `${box.INSTALL_DIR}/disk-reboots`
const WRITE_ATTEMPTS = 3
const FLUSH_SECONDS = 20

const reachWaitingBox = async ({host, open, readBoxes, connectSeconds = 180, waitSeconds = 900,
  pauseMs = 5000}) => {
  const boxes = await readBoxes()
  const targets = targetsOf({host, boxes})
    .map((target) => ({host: target, passwordFor: passwordForBox({host: target, readBoxes})}))
  const started = Date.now()
  let reached = false
  let shell = null
  for (;;) {
    shell ||= await openAny({targets, open})
    const facts = shell && await readFacts({shell}).catch((error) => {
      if (error.name !== 'TelnetError') throw error
      shell.close?.()
      shell = null
      return null
    })
    if (facts) {
      reached = true
      const state = boxStateOf(facts)
      if (SETTLED_STATES.has(state)) return {shell, facts}
      if (!WAITING_STATES.has(state)) {
        shell.close?.()
        throw refusalFor(state)
      }
    }
    if (Date.now() - started >= (reached ? waitSeconds : connectSeconds) * 1000) {
      shell?.close?.()
      throw notReached({reached})
    }
    await sleep(pauseMs)
  }
}

const targetsOf = ({host, boxes}) => {
  if (host) return [host]
  const known = boxes.filter((state) => state.mac && state.rootPassword)
  if (!known.length) {
    throw withAdvice(new Error('This computer has no saved login for a Freetvbox box.'),
      `${NOTHING_CHANGED} If the box is in Service Mode, add the address from the top right of ` +
      'the TV: freetvbox start-fetch <address>. If Freetvbox was on the box, use the computer ' +
      'that installed it.')
  }
  return known.map((state) => state.fallbackAddress || fallbackAddressOf(state.mac))
}

const openAny = async ({targets, open}) => {
  let refusedLogin = false
  for (const target of targets) {
    try {
      return await open(target)
    } catch (error) {
      if (error.code === 'auth') refusedLogin = true
    }
  }
  if (!refusedLogin) return null
  throw withAdvice(new Error('The box did not accept the logins saved on this computer.'),
    `${NOTHING_CHANGED} Use the computer that installed Freetvbox last on this box.`)
}

const readFacts = async ({shell}) => parseFacts((await shell.run(factsCommand())).output)

const readCopies = async ({shell}) => (await box.readEnvironment(shell)).copies

const isOriginal = (value) => !validateOriginal(value) && !hasOurTokens(value)

const prepareForWrite = async ({shell}) => {
  try {
    await requireFlushed({shell})
    const facts = await readFacts({shell})
    requireStillReady(facts)
    if (facts.hooked) await holdDiskRestarts({shell, diskReboots: facts.diskReboots})
  } catch (error) {
    throw error.advice ? error : withAdvice(error, `${NOTHING_CHANGED} Run the command again.`)
  }
}

const holdDiskRestarts = async ({shell, diskReboots}) => {
  try {
    const {code} = await shell.run(saveDiskReboots(DISK_REBOOT_LIMIT))
    if (code !== 0) throw new Error('The box\'s settings partition (/root) is not writable.')
    requireStillReady(await readFacts({shell}))
  } catch (error) {
    await shell.run(saveDiskReboots(diskReboots)).catch(() => {})
    throw error
  }
}

const saveDiskReboots = (count) => `echo ${count} > ${DISK_REBOOTS_FILE}.new && ` +
  `mv ${DISK_REBOOTS_FILE}.new ${DISK_REBOOTS_FILE} && sync`

const requireStillReady = (facts) => {
  const state = boxStateOf(facts)
  if (SETTLED_STATES.has(state)) return
  if (state === 'working') throw refusalFor(state)
  throw withAdvice(new Error('The state of the box changed while the installer waited.'),
    `${NOTHING_CHANGED} Run the command again.`)
}

const requireFlushed = async ({shell}) => {
  const {output} = await shell.run(`sync & flush=$!; waited=0; while kill -0 $flush 2>/dev/null ` +
    `&& [ $waited -lt ${FLUSH_SECONDS} ]; do sleep 1; waited=$((waited + 1)); done; ` +
    'kill -0 $flush 2>/dev/null && echo FLUSH_BUSY || echo FLUSH_DONE')
  if (/^FLUSH_DONE$/m.test(output)) return
  throw withAdvice(new Error('The hard drive still blocks the box, so the change can\'t be saved ' +
    'safely.'), `${NOTHING_CHANGED} Leave the box on for 10 minutes, then run the command again.`)
}

const writeBootSettings = async ({shell, original, runlevel, pauseMs = 2000}) => {
  await ensureValue({shell, name: 'MEMCONFIG', value: original, pauseMs})
  await ensureValue({shell, name: 'RUNLEVEL', value: runlevel, pauseMs})
}

const ensureValue = async ({shell, name, value, pauseMs}) => {
  for (let attempt = 1; ; attempt++) {
    try {
      if ((await readCopies({shell})).every((copy) => copy[name] === value)) return
      await box.writeEnvironmentValue({shell, name, value})
      return
    } catch (error) {
      if (attempt >= WRITE_ATTEMPTS || error.name === 'TelnetError') throw stoppedPartWay(error)
      await sleep(pauseMs)
    }
  }
}

export const PART_WAY = 'Leave the box on and run the command again. If the TV shows the factory test screen, ' +
  'add the address next to "IP" on that screen to the command.'

const stoppedPartWay = (error) => withAdvice(
  new Error(`The boot settings are not confirmed: ${error.message}`),
  PART_WAY)

const restart = ({shell}) => shell.run('setsid sh -c "sleep 2; reboot; sleep 60; reboot -n -f" ' +
  '</dev/null >/dev/null 2>&1 &').catch(() => {})

const showPlan = ({ui, facts, runlevel}) => {
  ui.title('Start without Freetvbox')
  ui.table([
    ['MAC address', facts.mac],
    ['Hard drive', facts.hooked ? 'not in use: the start-up stopped there' : 'not checked'],
    ['Change', 'the original boot settings go back; no file is deleted'],
    ['Starts next', runlevel === RUNLEVELS.fetch ? 'the Fetch software' : 'Service Mode'],
  ])
  ui.line()
  ui.info('Freetvbox does not start again on this box until you install it again.')
  ui.line()
}

const showOlderPlan = ({ui, facts, words: {hasFiles, ...kind}}) => {
  const words = olderBoxWords({hasFiles, ...kind})
  ui.title('Go back to the Fetch software')
  ui.table([
    ['MAC address', facts.mac],
    ['Change', `the box starts the Fetch software and not Service Mode; ${hasFiles
      ? 'the files of the earlier install are removed' : 'no file is deleted'}`],
  ])
  ui.line()
  ui.info(words.reason)
  ui.info(words.until)
  ui.info(words.risk)
  ui.line()
}

const stickAtDeadDrive = () => withAdvice(new Error(STICK_MESSAGE),
  `${NOTHING_CHANGED} Take the stick out of the box, then run the command again.`)

const refusalFor = (state) => state === 'working'
  ? withAdvice(new Error('The hard drive in this box works at the moment.'),
    `${NOTHING_CHANGED} Switch the box off at the wall and on again. If Freetvbox starts, ` +
    'download your recordings, then run "freetvbox uninstall <address>".')
  : withAdvice(new Error('An uninstall is running on this box.'),
    `${NOTHING_CHANGED} Wait until the TV shows "Uninstall stopped" or the box starts Freetvbox ` +
    'again.')

const notReached = ({reached}) => {
  if (reached) {
    return withAdvice(new Error('The box did not get to the point where the change is safe.'),
      `${NOTHING_CHANGED} Switch the box off at the wall and on again, then run the command again.`)
  }
  return withAdvice(new Error('No reply from the box.'),
    `${NOTHING_CHANGED} Connect the box straight to this computer with a network cable, turn ` +
    'Wi-Fi off on the computer, and switch the box on. Wait 2 minutes, then run the command again.')
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
