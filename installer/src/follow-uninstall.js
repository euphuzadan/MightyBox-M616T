import * as box from './box.js'
import {hasOurTokens, validateOriginal} from './memconfig.js'
import {findBoxes, freetvboxdStatus} from './discover.js'
import {boxNameIn} from './box-login.js'
import {isMac, loadBoxState} from './state.js'
import {sameMac} from './same-box.js'
import {openShell} from './telnet.js'
import {isOnFetchOverWifi, BETWEEN_WIFI_CHECKS_MS} from './wifi-proof.js'
import {parseUninstallState, phaseToShow, stateCommand, UNINSTALL_PHASES} from './uninstall-state.js'

export const NO_REPLY_MS = 600000
export const CHECK_AGAIN_MS = 150000

const NO_PROGRESS_MS = 1800000
const FETCH_RUNLEVEL = '1'
const SERVICE_RUNLEVEL = '4'
const SIGN_IN_MS = 6000
const PAUSE_MS = 1000
const SEARCH_EVERY_MS = 30000
const LOGIN_GONE_MS = 20000
const STOPPED_FOR_MS = 5000
const RESTARTING_FOR_MS = 15000
const LONG_ADVICE = / (?:Don't unplug the box|Plug in a network cable)\b/
const WATCH_SECONDS = 5
const WATCH_TIMEOUT_MS = 20000

export const followUninstall = async ({mac, hosts = [], isSetToFetch = false, wasAway = false,
  noReplyMs = NO_REPLY_MS, onStage = () => {}, onDetail = () => {}, isStopped = () => false, now = Date.now, pause = sleep,
  loadState = loadBoxState, open = openShell, status = freetvboxdStatus, find = findBoxes,
  onWifi = isOnFetchOverWifi}) => {
  if (!isMac(mac)) return {outcome: 'silent'}
  const {rootPassword, wifiMac} = await loadState(mac) || {}
  const run = {shell: null, isSet: isSetToFetch, away: wasAway, lastReply: now(),
    hosts: [...new Set(hosts.filter(Boolean))], searchedAt: null, silentSince: null,
    quietSince: null, stoppedSince: null, wifi: null, freetvboxAt: null,
    progress: null, progressAt: now(), filesStay: null}

  const signIn = async () => {
    for (const host of run.hosts) {
      const shell = await openAs({open, host, password: rootPassword, mac})
      if (shell) return shell
    }
    return null
  }

  const readBox = async () => {
    run.shell ??= await signIn()
    if (!run.shell) return null
    const seen = await run.shell.run(watchCommand(), {timeoutMs: WATCH_TIMEOUT_MS})
      .then(({output}) => parseWatch(output)).catch(() => null)
    if (sameMac(seen?.mac, mac)) return seen
    run.shell.close?.()
    run.shell = null
    return null
  }

  const verdictOf = (seen) => {
    run.filesStay = seen.filesStay ?? run.filesStay
    if (isStartedFor({seen, runlevel: SERVICE_RUNLEVEL}) && !seen.home) {
      return {outcome: 'service-mode'}
    }
    if (isSetForFetch(seen) && !seen.home) return {outcome: 'fetch', by: 'cable'}
    if (!isUninstalling(seen)) return null
    noteProgress(seen)
    run.away = true
    run.silentSince = null
    run.wifi = null
    run.freetvboxAt = null
    onDetail(seen.detail)
    if (isSetForFetch(seen) && seen.done.includes('boot-settings')) {
      if (!run.isSet) onStage('fetch')
      run.isSet = true
    }
    if (seen.phase !== UNINSTALL_PHASES.stopped) run.stoppedSince = null
    else run.stoppedSince ??= now()
    const hasStopped = run.stoppedSince !== null && now() - run.stoppedSince >= STOPPED_FOR_MS
    return hasStopped
      ? {outcome: 'stopped', level: seen.level, reason: seen.detail}
      : null
  }

  const noteProgress = ({phase, done, detail}) => {
    const progress = [phase, ...done, detail].join(' ')
    if (progress !== run.progress) Object.assign(run, {progress, progressAt: now()})
    if (now() - run.progressAt < NO_PROGRESS_MS) run.lastReply = now()
  }

  const isUninstalling = (seen) => Boolean(seen) &&
    [UNINSTALL_PHASES.running, UNINSTALL_PHASES.stopped].includes(seen.phase)

  const lookAround = async ({isReached}) => {
    const running = await freetvboxAt({hosts: run.hosts, mac, status})
    if (running) {
      run.wifi = null
      run.silentSince = null
      run.quietSince = null
      if (run.away) return {outcome: 'freetvbox'}
      run.freetvboxAt = now()
      return null
    }
    if (isReached) return null
    run.quietSince ??= now()
    run.away ||= now() - run.quietSince >= RESTARTING_FOR_MS
    if (run.isSet) {
      run.silentSince ??= now()
      if (now() - run.silentSince >= LOGIN_GONE_MS) return {outcome: 'fetch', by: 'cable'}
    }
    return await wifiVerdict() ?? await searchAgain()
  }

  const wifiVerdict = async () => {
    if (!wifiMac || now() < (run.wifi?.nextAt ?? 0)) return null
    const answered = await onWifi({wifiMac}).catch(() => false)
    if (answered && run.wifi?.answered) return {outcome: 'fetch', by: 'wifi'}
    run.wifi = {answered, nextAt: now() + BETWEEN_WIFI_CHECKS_MS}
    return null
  }

  const searchAgain = async () => {
    if (run.searchedAt !== null && now() - run.searchedAt < SEARCH_EVERY_MS) return null
    run.searchedAt = now()
    const found = await find().catch(() => [])
    const own = found.filter((entry) => sameMac(entry.mac, mac) ||
      isLoginOf({banner: entry.banner, mac}))
    run.hosts = [...new Set([...run.hosts, ...own.map(({host}) => host)])]
    return null
  }

  try {
    while (now() - run.lastReply < noReplyMs && !isStopped()) {
      const seen = await readBox()
      const verdict = (seen && verdictOf(seen)) ||
        (isUninstalling(seen) ? null : await lookAround({isReached: Boolean(seen)}))
      if (verdict) {
        return verdict.outcome === 'fetch'
          ? {...verdict, filesStay: run.filesStay, proof: {mac, by: verdict.by}}
          : verdict
      }
      await pause(PAUSE_MS)
    }
    const hasGivenUp = now() - run.lastReply >= noReplyMs
    return {outcome: hasGivenUp && run.freetvboxAt !== null ? 'freetvbox' : 'silent'}
  } finally {
    run.shell?.close?.()
  }
}

export const watchCommand = ({seconds = WATCH_SECONDS} = {}) => {
  const home = box.INSTALL_DIR
  return [
    `n=0; while [ $n -lt ${seconds} ] && [ -d ${home} ] && ` +
      `! grep -Fqx boot-settings ${home}/uninstall/done 2>/dev/null; do sleep 1; n=$((n+1)); done`,
    ...box.ENV_PARTITIONS.map((partition) => `strings ${partition} 2>/dev/null | ` +
      "grep -E '^(MEMCONFIG|RUNLEVEL)=' | sed 's/^/start /'; echo 'start end'"),
    `[ -e ${home} ] && echo 'home yes' || echo 'home no'`,
    `[ -e ${home}/uninstall/handover ] && echo 'files yes'`,
    `[ -e ${home} ] || { grep -q ' ${box.MOUNT_POINT} ' /proc/mounts && ` +
      `{ [ -e ${box.DATA_DIR} ] && echo 'files yes' || echo 'files no'; }; }`,
    stateCommand(),
  ].join('; ')
}

export const parseWatch = (output) => {
  const text = String(output)
  if (!/^state complete$/m.test(text)) return null
  const lines = text.split('\n').map((line) => line.trim())
  const copies = lines.filter((line) => line.startsWith('start ')).join('\n').split('start end')
    .slice(0, -1)
  const valueOf = (copy, name) => new RegExp(`^start ${name}=(.*)$`, 'm').exec(copy)?.[1] ?? null
  const [, home = null] = /^home (yes|no)$/m.exec(text) ?? []
  const state = parseUninstallState(text)
  return {
    ...state,
    phase: phaseToShow(state),
    home: home !== 'no',
    done: (/^done (.*)$/m.exec(text)?.[1] ?? '').split(/\s+/).filter(Boolean),
    detail: screenTextIn(lines),
    filesStay: {yes: true, no: false}[/^files (yes|no)$/m.exec(text)?.[1]] ?? null,
    starts: copies.map((copy) => ({memconfig: valueOf(copy, 'MEMCONFIG'),
      runlevel: valueOf(copy, 'RUNLEVEL')})),
  }
}

export const isSetForFetch = (seen) => isStartedFor({seen, runlevel: FETCH_RUNLEVEL})

const isStartedFor = ({seen: {starts}, runlevel}) => starts.length === box.ENV_PARTITIONS.length &&
  starts.every((start) => Boolean(start.memconfig) && !validateOriginal(start.memconfig) &&
    !hasOurTokens(start.memconfig) && start.runlevel === runlevel)

const screenTextIn = (lines) => {
  const at = lines.findIndex((line) => /^started (yes|no)$/.test(line))
  const [title, text] = at < 0 ? [] : lines.slice(at + 1, at + 3)
  if (!text || title === 'live yes') return null
  return stageIn(text) ?? text.split(LONG_ADVICE)[0].trim()
}

const stageIn = (text) => {
  const [, stage] = /^Stage \d+ of \d+: ([^.]+)\./.exec(text) ?? []
  return stage ? `${stage[0].toUpperCase()}${stage.slice(1)}` : null
}

const openAs = async ({open, host, password, mac}) => {
  const passwordFor = (prompt) => (isLoginOf({banner: prompt, mac}) ? password : null)
  const shell = await open({host, passwordFor, timeoutMs: SIGN_IN_MS}).catch(() => null)
  if (!shell) return null
  const {output} = await shell.run('cat /sys/class/net/eth0/address', {timeoutMs: SIGN_IN_MS})
    .catch(() => ({output: ''}))
  if (sameMac(output.trim(), mac)) return shell
  shell.close?.()
  return null
}

const isLoginOf = ({banner, mac}) => {
  const name = boxNameIn(banner)
  return Boolean(name) && mac.replace(/:/g, '').toLowerCase().endsWith(name)
}

const freetvboxAt = async ({hosts, mac, status}) => {
  const answers = await Promise.all(hosts.map((host) => status({host}).catch(() => null)))
  return answers.some((answer) => sameMac(answer?.mac, mac))
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
