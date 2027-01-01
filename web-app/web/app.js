import {$, api, askToConfirm, copiedByClipboard, copiedBySelection, el, NEEDS_PIN, pageScroller,
  readableError, requestHeaders, toast, UNREACHABLE} from './dom.js'
import {countText, sizeText} from './format.js'
import {loadGuide, loadScheduled, wireGuide} from './guide.js'
import {loadRadioGuide} from './radio.js'
import {startIntro} from './intro.js'
import {BLANK_PIN_ENTRY, PAIRING_MIN_MS, PIN_LENGTH, canRetryPin, pairedHold, pinAnswer, pinAfterFailure,
  pinAfterTyping, pinChecking, shouldCheckPin} from './pin-entry.js'
import {wireInvite} from './invite.js'
import {forgetNewKeyAway, refreshAgents} from './agents.js'
import {loadAppLogin, wireAppLogin} from './app-login.js'
import {renderSettingsLock, wireSettingsLock} from './settings-lock.js'
import {DESKTOP, isDesktop} from './desktop.js'
import {createVolumeAnswer} from './volume-answer.js'
import {closeGamepad, openGamepad, stopWatchingGame, watchGame, wireGamepad} from './gamepad.js'
import {autoPadMode} from './gamepad-layouts.js'
import {gamesSummary, renderGames, wireGamesSort} from './games-table.js'
import {createScrollMemory, entryStateWithKey, restoreScrollTop} from './scroll-memory.js'
import {startTyping, stopTyping, wireTyping} from './typing.js'
import {boxSummaries, hashOf, routeOf, tabsOf} from './settings-routes.js'
import {setSettingsSummaries, showSettingsPage, wireSettings} from './settings.js'
import {loadKids} from './kids.js'
import {loadParental, parental} from './parental.js'
import {cancelPin, enterView, openSettings, wireSettingsVisit} from './settings-visit.js'
import {followHashLinksInPage} from './hash-links.js'
import {refreshOnNow} from './stores/on-now.js'
import {refreshDeveloperKeys, refreshFavouriteChoices, refreshSettings, statusStore} from './stores/settings.js'
import {readKeepDeleted, refreshDeleted, refreshRecordings} from './stores/recordings.js'
import {refreshStatusChecks, statusChecks} from './stores/status-checks.js'
import {signalSummary} from './status-text.js'
import {mountGuideView} from './views/guide-view.js'
import {mountRemoteSide, refreshRemoteSide} from './views/remote-side-view.js'
import {mountSettingsViews} from './views/settings-view.js'
import {mountBackupView} from './views/backup-view.js'
import {refreshLastBackup} from './backup.js'
import {refreshStreams} from './streams.js'
import {mountDeveloperViews} from './views/developer-view.js'
import {mountStreamsView} from './views/streams-view.js'
import {mountTunerSharingView} from './views/tuner-sharing-view.js'
import {refreshTunerSharing} from './tuner-sharing.js'
import {mountSheets} from './views/sheets-view.js'
import {mountDashboard} from './views/dashboard-view.js'
import {mountOnNowView} from './views/on-now-view.js'
import {refreshScheduled} from './stores/scheduled.js'
import {mountDeletedView} from './views/deleted-view.js'
import {mountRecordingsView} from './views/recordings-view.js'
import {mountScheduledView} from './views/scheduled-view.js'

const MEGABYTE = 1024 * 1024
const GAME_MEGABYTES = {nes: 4, gb: 4, gbc: 4, sfc: 8, smc: 8, gba: 32, md: 8, gen: 8, sms: 4,
  gg: 4, a26: 1, cue: 1024, bin: 1024, chd: 1024, pbp: 1024}

const remote = {padMode: 'arrows', openedFrom: null}
const session = {paired: false, statusChecked: false}
let pinEntry = BLANK_PIN_ENTRY
let introDone = Promise.resolve()
const library = {games: null}

const start = async () => {
  const pin = takeLinkedPin()
  showPressedStatesOnTouch()
  introDone = Promise.resolve(startIntro()).catch(() => {})
  startScrollMemory()
  wirePairing()
  wireRemote()
  wireTyping()
  wireForget()
  wireInvite()
  wireDeveloper()
  wireAppLogin()
  wireSettingsLock()
  wireSettings()
  wireSettingsVisit()
  wireGuide()
  wireWatchElsewhere()
  wireGames()
  mountRecordingsView($('recordings-app'))
  mountDeletedView($('deleted-app'))
  mountScheduledView($('scheduled-app'))
  mountOnNowView({target: $('on-now-body'), kind: 'tv'})
  mountGuideView($('guide-app'))
  mountSettingsViews()
  mountBackupView($('backup'))
  mountStreamsView($('streams'))
  mountDeveloperViews()
  mountTunerSharingView($('tuner-sharing'))
  mountRemoteSide($('remote-side'))
  mountSheets()
  mountDashboard($('settings-dashboard'))
  mountOnNowView({target: $('radio-body'), kind: 'radio'})
  matchMedia(DESKTOP).addEventListener('change', () => {
    drawGames()
    markCurrentTabs(document.body.dataset.view)
  })
  document.addEventListener('visibilitychange', lookAgain)
  window.addEventListener('hashchange', (event) => arriveAtHash(event.oldURL))
  followHashLinksInPage({onArrive: arriveAtHash})
  await showCurrentView({pin})
}

const arriveAtHash = (oldURL) => {
  const pin = takeLinkedPin()
  const {top} = moveToArrivedEntry()
  stampOrigin(hashOf(oldURL))
  showCurrentView({pin})
  restoreScroll(top)
}

const showPressedStatesOnTouch = () =>
  document.addEventListener('touchstart', () => {}, {passive: true})

const scrollMemory = createScrollMemory()
const RESTORE_LIMIT_MS = 1500
const RESTORE_RETRY_MS = 50
const USER_SCROLL_EVENTS = ['wheel', 'touchstart', 'keydown', 'pointerdown']
let currentEntryKey = null
let activeRestore = null

const stampEntryKey = (key) => {
  history.replaceState(entryStateWithKey({state: history.state, key}), '')
  return key
}

const startScrollMemory = () => {
  if ('scrollRestoration' in history) history.scrollRestoration = 'manual'
  currentEntryKey = stampEntryKey(history.state?.entryKey || scrollMemory.arrive(null).key)
}

const moveToArrivedEntry = () => {
  scrollMemory.leave({key: currentEntryKey, scrollY: pageScroller().scrollTop})
  const arrival = scrollMemory.arrive(history.state)
  currentEntryKey = stampEntryKey(arrival.key)
  return arrival
}

const stampOrigin = (cameFrom) => {
  if (history.state && 'cameFrom' in history.state) return
  history.replaceState({...history.state, cameFrom}, '')
}

const frameOrTimeout = (run) => {
  let ran = false
  const once = () => {
    if (ran) return
    ran = true
    run()
  }
  requestAnimationFrame(once)
  setTimeout(once, RESTORE_RETRY_MS)
}

const restoreScroll = (top) => {
  activeRestore?.cancel()
  const cancelOnUserScroll = () => restore.cancel()
  const stopListening = () => USER_SCROLL_EVENTS
    .forEach((type) => window.removeEventListener(type, cancelOnUserScroll))
  const restore = restoreScrollTop({
    top,
    maxScrollY: () => {
      const scroller = pageScroller()
      return Math.max(0, scroller.scrollHeight - scroller.clientHeight)
    },
    scrollTo: (target) => pageScroller().scrollTo(0, target),
    nextAttempt: frameOrTimeout,
    now: () => performance.now(),
    limitMs: RESTORE_LIMIT_MS,
    onDone: stopListening,
  })
  activeRestore = restore
  if (restore.isDone()) return
  USER_SCROLL_EVENTS.forEach((type) =>
    window.addEventListener(type, cancelOnUserScroll, {once: true, passive: true}))
}

const takeLinkedPin = () => {
  const pin = /^#pair=(\d{6})$/.exec(location.hash)?.[1]
  if (pin) history.replaceState(null, '', `${location.pathname}#remote`)
  return pin
}

const showCurrentView = async ({pin, hold} = {}) => {
  cancelPin()
  const route = routeInAddress()
  const wasPaired = session.paired
  const entersSettings = route.view === 'settings' && document.body.dataset.view !== 'settings'
  let isShown = wasPaired && !entersSettings
  if (isShown) showView(route)
  const showIfStillWanted = () => {
    if (!wasPaired && !isShown && location.hash === route.shownAt) showView(route)
  }
  try {
    if (route.view === 'settings' && !await openSettings({ready: introDone})) {
      return leaveLockedSettings(route)
    }
    if (location.hash !== route.shownAt) return
    if (entersSettings && (session.paired || parental.unlocked)) {
      isShown = true
      showView(route)
    }
    const loading = Promise.all([loadView(route.view), firstStatusCheck(route.view)])
    loading.catch(() => {})
    await hold
    await loading
    session.paired = true
    showIfStillWanted()
  } catch (error) {
    if (error.status === 401) {
      showPairing()
      if (pin) await redeemLinkedPin(pin)
      return
    }
    showIfStillWanted()
    toast(error.message)
  }
}

const leaveLockedSettings = ({shownAt}) => {
  if (location.hash !== shownAt) return
  const cameFrom = history.state?.cameFrom
  const hasViewBefore = typeof cameFrom === 'string' && routeOf(cameFrom).view !== 'settings'
  if (hasViewBefore) history.back()
  else location.replace('#remote')
}

const lookAgain = async () => {
  const {view} = document.body.dataset
  if (document.visibilityState !== 'visible') return
  if (view === 'settings' && !await lockStillOpen()) return
  if (document.body.dataset.view !== view) return
  try {
    await loadView(view)
  } catch (error) {
    if (error.status === 401) return showPairing()
    toast(error.message)
  }
}

const lockStillOpen = async () => {
  const route = routeInAddress()
  const open = await openSettings().catch(() => true)
  if (!open) leaveLockedSettings(route)
  return open
}

const routeInAddress = () => {
  const route = routeOf(location.hash)
  if (route.address && route.address !== location.hash) {
    history.replaceState(history.state, '', route.address)
  }
  return {...route, shownAt: location.hash}
}

const showPairing = () => {
  session.paired = false
  showView({view: 'pair'})
}

const loadView = async (name) => {
  if (name === 'settings') {
    return Promise.all([loadStatus(), refreshSettings(), refreshFavouriteChoices(), loadParental(),
      loadKids(), refreshLastBackup(), refreshStreams(), refreshTunerSharing(),
      refreshAgents()])
  }
  if (name === 'remote') return loadRemote()
  if (name === 'recordings') {
    return Promise.all([refreshRecordings(), refreshScheduled(), refreshDeletedQuietly(),
      readKeepDeleted()])
  }
  if (name === 'deleted') {
    return Promise.all([refreshDeleted(), refreshScheduled(), readKeepDeleted()])
  }
  if (name === 'guide') return loadGuide()
  if (name === 'radio-guide') return loadRadioGuide()
  if (name === 'on-now' || name === 'live-radio') return refreshOnNow()
  if (name === 'scheduled') return Promise.all([loadScheduled(), refreshDeletedQuietly()])
  if (name === 'watch') return loadWatch()
  if (name === 'games') return loadGames()
}

const refreshDeletedQuietly = () => refreshDeleted().catch((error) => {
  if (error.status === 401) throw error
})

const loadStatus = async () => {
  const [status] = await Promise.all([api('GET', 'status'), refreshStatusChecks()])
  renderStatus(showBoxName(status))
}

const firstStatusCheck = async (name) => {
  if (session.statusChecked || name === 'settings') return
  session.statusChecked = true
  showBoxName(await api('GET', 'status'))
}

const showBoxName = (status) => {
  const name = status?.freetvboxd?.box_name || 'MightyBox'
  document.title = name
  document.querySelector('meta[name="apple-mobile-web-app-title"]')?.setAttribute('content', name)
  return status
}

const loadRemote = async () => {
  await api('GET', 'text').catch((error) => {
    if (error.status === 401) throw error
  })
  if (isDesktop()) refreshRemoteSide().catch((error) => toast(error.message))
}

const GUIDE_VIEWS = {guide: 'tv', 'radio-guide': 'radio'}

const elementOfView = (name) => (GUIDE_VIEWS[name] ? 'guide' : name)

const showView = (route) => {
  const name = route.view
  for (const view of document.querySelectorAll('.view')) {
    view.hidden = view.id !== `view-${elementOfView(name)}`
  }
  $('tabs').hidden = name === 'pair'
  document.body.dataset.view = name
  if (GUIDE_VIEWS[name]) $('view-guide').dataset.kind = GUIDE_VIEWS[name]
  if (name === 'settings') showSettingsPage(route)
  enterView(name)
  forgetNewKeyAway(route)
  markCurrentSegments()
  if (name === 'remote') startTyping()
  else stopTyping()
  if (name === 'remote') watchGame()
  else stopWatchingGame()
  if (name === 'remote' && remote.padMode === 'gamepad') openGamepad()
  else closeGamepad()
  if ($('programme').open) $('programme').close()
  markCurrentTabs(name)
}

const markCurrentTabs = (name) => {
  const tabs = [...$('tabs').querySelectorAll('a')]
  const shown = tabs.filter((tab) => getComputedStyle(tab).display !== 'none')
  const current = tabsOf(name)
    .map((view) => shown.find((tab) => tab.dataset.view === view))
    .find(Boolean)
  for (const tab of tabs) tab.toggleAttribute('aria-current', tab === current)
}

const markCurrentSegments = () => {
  for (const link of document.querySelectorAll('.segments a')) {
    link.toggleAttribute('aria-current', link.getAttribute('href') === location.hash)
  }
}

const wirePairing = () => {
  $('pair-show').addEventListener('click', showPin)
  $('pair-type').addEventListener('click', showPinForm)
  $('pair-again').addEventListener('click', showPin)
  $('pair-pin').addEventListener('input', typePin)
  $('pair-form').addEventListener('submit', submitPin)
}

const showPin = async () => {
  pairMessage('')
  try {
    await api('POST', 'pair/start')
    if (pinEntry.checking) return
    showPinForm()
    pairMessage('The code stays on the TV for two minutes. If Settings are locked, ' +
      'type the Settings PIN on the TV first.')
  } catch (error) {
    if (!pinEntry.checking) pairFailure(error.message)
  }
}

const showPinForm = () => {
  pairMessage('')
  showPairButtons(false)
  $('pair-form').hidden = false
  $('pair-pin').value = ''
  $('pair-retry').hidden = true
  pinEntry = BLANK_PIN_ENTRY
  $('pair-pin').focus()
}

const showPairButtons = (shown) => {
  $('pair-show').hidden = !shown
  $('pair-type').hidden = !shown
}

const redeemLinkedPin = async (pin) => {
  if (pinEntry.checking) return
  showPairButtons(false)
  $('pair-form').hidden = false
  $('pair-pin').value = pin
  await checkPin(pin)
}

const typePin = () => {
  const field = $('pair-pin')
  const hadFailed = pinEntry.failed
  pinEntry = pinAfterTyping(pinEntry, field.value)
  if (field.value !== pinEntry.digits) field.value = pinEntry.digits
  if (hadFailed) pairMessage('')
  if (shouldCheckPin(pinEntry)) checkPin(pinEntry.digits)
}

const submitPin = (event) => {
  event.preventDefault()
  if (pinEntry.digits.length !== PIN_LENGTH) return pairFailure('Type all six digits.')
  if (shouldCheckPin(pinEntry)) checkPin(pinEntry.digits)
}

const checkPin = async (pin) => {
  pinEntry = pinChecking(pin)
  showPairStep('pairing')
  try {
    const request = api('POST', 'pair', {pin, name: deviceName()})
    await pinAnswer({request, minimumMs: PAIRING_MIN_MS, introDone})
  } catch (error) {
    return showPairFailure(error)
  }
  showPairStep('paired')
  history.replaceState(null, '', '#remote')
  await showCurrentView({hold: pairedHold()})
  resetPairing()
}

const PAIR_WORDS = {typing: '', pairing: 'Pairing…', paired: 'Paired'}

const showPairStep = (step) => {
  const typing = step === 'typing'
  pairMessage('')
  $('pair-pin').disabled = !typing
  $('pair-again').hidden = !typing
  $('pair-retry').hidden = true
  $('pair-progress').hidden = typing
  $('pair-progress').classList.toggle('is-paired', step === 'paired')
  $('pair-word').textContent = PAIR_WORDS[step]
}

const showPairFailure = ({status, message}) => {
  pinEntry = pinAfterFailure(pinEntry, status)
  showPairStep('typing')
  $('pair-pin').value = pinEntry.digits
  $('pair-retry').hidden = !canRetryPin(status)
  $('pair-pin').focus()
  pairFailure(message)
}

const resetPairing = () => {
  pinEntry = BLANK_PIN_ENTRY
  showPairStep('typing')
  $('pair-form').hidden = true
  showPairButtons(true)
}

const wireRemote = () => {
  for (const button of document.querySelectorAll('[data-key]')) {
    button.addEventListener('click', () => sendKey(button))
  }
  $('pad-toggle').addEventListener('click', () => choosePadMode(remote.padMode === 'numbers'
    ? 'arrows'
    : 'numbers'))
  $('gamepad-toggle').addEventListener('click', () => choosePadMode(remote.padMode === 'gamepad'
    ? 'arrows'
    : 'gamepad'))
  $('gamepad-exit').addEventListener('click', () => choosePadMode('arrows'))
  wireGamepad({postKey, onGameChange: followGame})
  setPadMode('arrows')
}

const choosePadMode = (mode) => {
  remote.openedFrom = null
  setPadMode(mode)
}

const followGame = ({wasPlaying, playing}) => {
  const next = autoPadMode({wasPlaying, playing, padMode: remote.padMode,
    openedFrom: remote.openedFrom})
  remote.openedFrom = next.openedFrom
  if (next.padMode !== remote.padMode) setPadMode(next.padMode)
}

const setPadMode = (mode) => {
  remote.padMode = mode
  document.body.dataset.padMode = mode
  $('pad-toggle').setAttribute('aria-pressed', String(mode === 'numbers'))
  $('gamepad-toggle').setAttribute('aria-pressed', String(mode === 'gamepad'))
  $('dpad').hidden = mode !== 'arrows'
  $('numpad').hidden = mode !== 'numbers'
  if (mode === 'gamepad') openGamepad()
  else closeGamepad()
}

const sendKey = async (button) => {
  navigator.vibrate?.(8)
  button.classList.add('sent')
  setTimeout(() => button.classList.remove('sent'), 160)
  const key = button.dataset.key
  await tapKey(key, () => postKey(key))
}

const tapKey = createVolumeAnswer({
  ask: async () => (await api('GET', 'keys/answer')).answer,
  tell: () => toast('The TV did not take the volume key'),
})

const postKey = async (name) => {
  try {
    await api('POST', `keys/${name}`)
    return true
  } catch (error) {
    if (error.status === 401) showPairing()
    else toast(error.message)
    return false
  }
}

const wireGames = () => {
  $('games-file').addEventListener('change', uploadGames)
  wireGamesSort()
}

const loadGames = async () => {
  const {files, free_bytes: free} = await api('GET', 'games')
  library.games = files
  $('games-summary').textContent = gamesSummary(files, free)
  drawGames()
}

const drawGames = () => renderGames({games: library.games ?? [], desktop: isDesktop(),
  onDelete: confirmGameDelete})

const confirmGameDelete = (game) => askToConfirm({
  title: 'Delete this game?',
  body: `${game.name}. This deletes the game file and its saved progress from the box.`,
  action: 'Delete',
  onConfirm: async () => {
    await api('DELETE', `games/files/${encodeURIComponent(game.file)}`)
    toast('Game deleted')
    await loadGames()
  },
})

const uploadGames = async (event) => {
  const chosen = [...event.target.files]
  event.target.value = ''
  let added = 0
  for (const [index, file] of chosen.entries()) {
    const megabytes = GAME_MEGABYTES[file.name.split('.').pop().toLowerCase()] ?? 0
    if (file.size > megabytes * MEGABYTE) {
      toast(megabytes
        ? `${file.name} is too big. Files of this type can be up to ` +
          `${sizeText(megabytes * MEGABYTE)}`
        : `${file.name}: MightyBox cannot play this type of file`)
      await new Promise((done) => setTimeout(done, 3000))
      continue
    }
    if (!await openSettings()) {
      toast(NEEDS_PIN)
      break
    }
    toast(`Adding ${file.name} (${index + 1} of ${chosen.length})`)
    try {
      await uploadGame(file)
      added += 1
    } catch (error) {
      toast(`${file.name}: ${error.message}`)
      await new Promise((done) => setTimeout(done, 3000))
    }
  }
  await loadGames()
  if (added) toast(`${countText(added, 'game')} added`)
}

const uploadGame = async (file) => {
  const response = await fetch(`/api/v1/games/files/${encodeURIComponent(file.name)}`, {
    method: 'PUT', credentials: 'same-origin', body: file,
    headers: {...requestHeaders(), 'Content-Type': 'application/octet-stream'},
  }).catch(() => { throw new Error(UNREACHABLE) })
  if (response.ok) return
  const data = await response.json().catch(() => ({}))
  throw new Error(readableError(data.error))
}

const wireWatchElsewhere = () => {
  $('playlist-copy').addEventListener('click', copyPlaylistAddress)
}

const loadWatch = async () => {
  const {playlist, live_channel: liveChannel} = await api('GET', 'media')
  $('playlist-address').value = playlist
  $('playlist-get').href = playlist
  $('live-now').textContent = liveChannel
    ? `${liveChannel} is playing on another screen now.`
    : 'Nothing is playing on another screen now.'
}

const copyPlaylistAddress = async () => {
  const field = $('playlist-address')
  if (await copiedByClipboard(field.value) || copiedBySelection(field)) {
    field.blur()
    window.getSelection()?.removeAllRanges()
    return toast('URL copied')
  }
  field.focus()
  field.select()
  toast('Select the URL, then copy it.')
}

const renderStatus = (reply) => {
  const {freetvboxd, network} = reply
  statusStore.reply = reply
  setSettingsSummaries(boxSummaries({freetvboxd, network,
    weakSignal: signalSummary(statusChecks.signal)}))
  showSettingsPage(routeOf(location.hash))
  $('about-version').textContent = freetvboxd?.version || ''
  renderDeveloper(freetvboxd?.developer).catch((error) => toast(error.message))
  loadAppLogin()
  renderSettingsLock()
}

const wireDeveloper = () => {
  $('developer-form').addEventListener('submit', addDeveloperKey)
}

const renderDeveloper = async (developer) => {
  $('developer-form').hidden = !(developer?.enabled && developer.ready)
  if (!developer) {
    statusStore.developerKeys = []
    return
  }
  await refreshDeveloperKeys()
}

const addDeveloperKey = async (event) => {
  event.preventDefault()
  const key = $('developer-key').value.trim()
  if (/PRIVATE KEY/.test(key)) {
    $('developer-key').value = ''
    return toast('That is a private key. Never share it. Paste the .pub file instead.')
  }
  if (!key) return toast('Paste a public key first.')
  try {
    const {result} = await api('POST', 'developer/keys', {key, name: deviceName()})
    $('developer-key').value = ''
    toast(result === 'already_added' ? 'That key is already added.' : 'Key added')
    await refreshDeveloperKeys()
  } catch (error) {
    if (error.status === 401) return showPairing()
    toast(error.message)
  }
}

const wireForget = () => {
  $('forget').addEventListener('click', () => askToConfirm({
    title: 'Forget this device?',
    body: 'This device stops controlling the TV. You can pair it again with a new code.',
    action: 'Forget',
    onConfirm: async () => {
      await api('POST', 'forget')
      showPairing()
    },
  }))
}

const pairMessage = (text) => showPairMessage({text, failed: false})

const pairFailure = (text) => showPairMessage({text, failed: true})

const showPairMessage = ({text, failed}) => {
  $('pair-message').textContent = text
  $('pair-message').classList.toggle('failed', failed)
}

const deviceName = () => {
  const agent = navigator.userAgent
  if (/iPhone/.test(agent)) return 'iPhone'
  if (/iPad/.test(agent)) return 'iPad'
  if (/Android/.test(agent)) return 'Android device'
  return 'Browser'
}

start()
