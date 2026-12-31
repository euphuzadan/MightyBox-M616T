import {app, BrowserWindow, Menu, Notification, clipboard, dialog, ipcMain, nativeTheme, powerSaveBlocker,
  session, shell} from 'electron'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath, pathToFileURL} from 'node:url'
import {finishNotice, stopNotice} from './finish-notice.js'
import {closeWords, signalCloseWords, sshCloseWords} from './renderer/stopped-words.js'
import {createRunLog, NEW_DISCUSSION, ownName} from '../../installer/src/run-log.js'
import {catchStrayErrors, strayWords} from '../../installer/src/stray-errors.js'
import {createLaunchGuard} from './launch-guard.js'
import {createStartWatch, isOneColour, relaunchArgs, relaunchedRung} from './start-watch.js'
import {createInstallAccessRecord, grantSandboxReadAccess} from './install-access.js'
import {REPAIR_LABEL} from '../../installer/src/ownership.js'

const LINKS = {
  help: 'https://github.com/euphuzadan/MightyBox-M616T#readme',
  command: 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/installer/README.md',
  ownership: 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/faq.md#is-my-box-mine-to-change',
  drive: 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/hard-drive.md',
  memorySetting: 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/troubleshooting.md#no-memory-setting',
  serviceMode: 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/service-mode.md',
  discussions: 'https://github.com/euphuzadan/MightyBox-M616T/discussions',
  newest: 'https://github.com/euphuzadan/MightyBox-M616T/releases'
}
const DRAW_WAIT_MS = 10000
const PICTURE_WAIT_MS = 5000
const PICTURE_RETRY_MS = 500
const MAX_LOGGED_STOPS = 10
const ERR_ABORTED = -3
const NO_GPU_CRASH_LIMIT = 'disable-gpu-process-crash-limit'
const GRAPHICS_STEPS = [
  {name: 'normal graphics', apply: () => null},
  {name: 'hardware acceleration off', apply: () => app.disableHardwareAcceleration()},
  {name: 'hardware acceleration and GPU sandbox off', apply: () => {
    app.disableHardwareAcceleration()
    app.commandLine.appendSwitch('disable-gpu-sandbox')
    app.commandLine.appendSwitch(NO_GPU_CRASH_LIMIT)
  }}
]
const distDir = path.dirname(fileURLToPath(import.meta.url))
const rendererPage = path.join(distDir, 'renderer', 'index.html')
const rendererUrl = pathToFileURL(rendererPage).href

const state = {window: null, controller: null, log: null, startWatch: null, rung: 0, hasRunOut: false,
  drawTimer: null, processStops: 0, run: null, isQuitting: false, isReloadOffered: false,
  blocker: null, closingAfterRun: false, isErrorShown: false, notification: null, faultReady: null}

const main = async () => {
  if (!usesFakeBox()) {
    dialog.showErrorBox('MightyBox source preview',
      'Installation and device management are disabled in this preview. No box was contacted.')
    return app.quit()
  }
  if (process.env.FREETVBOX_USER_DATA) app.setPath('userData', process.env.FREETVBOX_USER_DATA)
  if (!app.requestSingleInstanceLock()) return app.quit()
  // The inherited installer resolves its credential directory at import time.
  // Keep simulated log rotation and all installer state under Electron's profile.
  const simulatorState = path.join(app.getPath('userData'), 'simulator-state')
  process.env.FREETVBOX_HOME = simulatorState
  state.log = createRunLog({folder: path.join(simulatorState, 'logs'), version: APP_VERSION})
  state.log.start('app')
  catchStrayErrors({log: state.log.write, onError: tellStrayError})
  beginLaunch()
  repairInstallFolderAccess()
  app.enableSandbox()
  app.setAboutPanelOptions({
    applicationName: 'MightyBox Installer',
    applicationVersion: APP_VERSION,
    copyright: 'Free and open source under the GPL-3.0-or-later licence.',
    credits: 'MightyBox is a fork of James Furey’s Freetvbox. It is not made, endorsed, or supported by ' +
      'Fetch TV. The Figtree font is under the SIL Open Font Licence 1.1. ' +
      'The music of the channel search is “Local Forecast – Elevator” by Kevin MacLeod ' +
      '(incompetech.com), licensed under CC BY 4.0.'
  })
  app.on('second-instance', focusWindow)
  app.on('window-all-closed', () => app.quit())
  app.on('before-quit', () => {
    state.isQuitting = true
    state.startWatch.quit()
  })
  app.on('quit', () => state.log.finish())
  app.on('child-process-gone', (_event, details) => onChildProcessGone(details))
  app.on('web-contents-created', (_event, contents) => lockDownContents(contents))
  const [{createController}, {createFakeCore}] = await Promise.all([
    import('./controller.js'), import('./fake-core.js')
  ])
  app.whenReady().then(() => start(createController, createFakeCore))
}

const start = (createController, createFakeCore) => {
  nativeTheme.themeSource = 'dark'
  blockRemoteRequests()
  Menu.setApplicationMenu(buildMenu())
  const controller = createController({
    core: createFakeCore(),
    appVersion: APP_VERSION,
    emit: (event) => {
      send('run:event', event)
      callBack(stopNotice(event))
    },
    writeClipboard: (text) => clipboard.writeText(text),
    runLog: state.log
  })
  state.controller = controller
  registerIpc(controller)
  logGraphicsCard()
  if (state.hasRunOut) return offerCommandLine()
  state.window = createWindow(controller)
}

const usesFakeBox = () => process.env.FREETVBOX_FAKE_BOX === '1' && !app.isPackaged

const createWindow = (controller) => {
  const window = new BrowserWindow({
    useContentSize: true,
    width: 1000,
    height: 820,
    minWidth: 760,
    minHeight: 640,
    title: 'MightyBox Installer (simulation)',
    show: false,
    autoHideMenuBar: true,
    backgroundColor: '#0b1117',
    webPreferences: {
      preload: path.join(distDir, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      webSecurity: true,
      autoplayPolicy: 'no-user-gesture-required',
      spellcheck: false
    }
  })
  window.once('ready-to-show', () => showWindow(window))
  window.on('close', (event) => confirmCloseDuringRun({event, window, controller}))
  window.on('unresponsive', () => state.log.write('The window does not respond.'))
  window.on('responsive', () => state.log.write('The window responds again.'))
  window.webContents.on('render-process-gone', (_event, details) => onPageGone({window, details}))
  window.webContents.on('did-fail-load', (_event, code, description, _url, isMainFrame) =>
    onLoadFailure({window, code, description, isMainFrame}))
  state.drawTimer = setTimeout(() => failStart('The window did not draw in time'), drawWaitMs())
  loadPage(window)
  return window
}

const loadPage = (window) => {
  const fault = activeFault()
  if (fault) return loadWithFault({window, fault})
  window.loadFile(rendererPage).catch(() => null)
}

const showWindow = (window) => {
  if (window.isDestroyed() || window.isVisible()) return
  if (process.env.FREETVBOX_QUIET_WINDOW === '1' && !app.isPackaged) window.showInactive()
  else window.show()
}

const beginLaunch = () => {
  const maxRung = GRAPHICS_STEPS.length - 1
  const guard = createLaunchGuard({folder: app.getPath('userData'), maxRung,
    electronVersion: process.versions.electron})
  const {rung, hasLastStartFailed, hasRunOut} = guard.begin({pid: process.pid,
    relaunchedRung: relaunchedRung({argv: process.argv, maxRung})})
  Object.assign(state, {rung, hasRunOut})
  state.startWatch = createStartWatch({guard, rung, log: state.log.write,
    isRunning: () => Boolean(state.controller?.isRunning()),
    relaunch: relaunchWith, giveUp: offerCommandLine})
  state.log.write(`Starting version ${APP_VERSION} on ${process.platform} ${process.arch} ` +
    `(${os.release()}), Electron ${process.versions.electron}, graphics step ${rung} ` +
    `(${GRAPHICS_STEPS[rung].name}).`)
  if (hasLastStartFailed) state.log.write('The last start closed before the window had drawn.')
  if (hasRunOut) state.log.write('That was the last graphics step.')
  GRAPHICS_STEPS[rung].apply()
  if (hasRunOut) app.commandLine.appendSwitch('in-process-gpu')
}

const relaunchWith = (rung) => {
  state.log.finish('the app opens again with simpler graphics')
  app.relaunch({args: relaunchArgs({argv: process.argv, rung})})
  app.exit(0)
}

const failStart = (reason) => {
  if (state.isQuitting || !state.startWatch.isWaiting()) return
  clearTimeout(state.drawTimer)
  logGraphicsStatus()
  state.startWatch.fail(reason)
}

const onDrawn = async () => {
  clearTimeout(state.drawTimer)
  if (state.startWatch.isGood() || !state.window) return
  showWindow(state.window)
  await state.faultReady
  if (await hasBlankPicture(state.window)) return failStart('The picture of the window is one colour')
  if (state.isQuitting || state.window.isDestroyed() || state.window.webContents.isCrashed()) return
  state.startWatch.succeed()
  logGraphicsStatus()
}

const hasBlankPicture = async (window) => {
  if (!await isPictureOneColour(window)) return false
  await delay(PICTURE_RETRY_MS)
  return isPictureOneColour(window)
}

const isPictureOneColour = async (window) => {
  if (window.isDestroyed()) return false
  const picture = await Promise.race([window.webContents.capturePage().catch(() => null),
    delay(PICTURE_WAIT_MS)])
  if (picture && !picture.isEmpty()) return isOneColour(picture.toBitmap())
  state.log.write('No picture of the window was available to check.')
  return false
}

const delay = (ms) => new Promise((resolve) => { setTimeout(resolve, ms) })

const onChildProcessGone = ({type, reason, exitCode}) => {
  if (reason === 'clean-exit') return
  if (type === 'GPU') stayOpenWithoutGpu()
  if (state.isQuitting) return
  state.processStops += 1
  if (state.processStops <= MAX_LOGGED_STOPS) {
    state.log.write(`The ${type} process stopped: ${reason}, exit code ${exitCode}.`)
  }
  if (type === 'GPU' && !state.hasRunOut) failStart('The GPU process stopped before the window had drawn')
}

const stayOpenWithoutGpu = () => {
  const hasSimplerMode = app.getGPUFeatureStatus().gpu_compositing !== 'disabled_software'
  if (hasSimplerMode || app.commandLine.hasSwitch(NO_GPU_CRASH_LIMIT)) return
  app.commandLine.appendSwitch(NO_GPU_CRASH_LIMIT)
}

const onPageGone = ({window, details: {reason, exitCode}}) => {
  if (state.isQuitting || reason === 'clean-exit') return
  state.log.write(`The page process stopped: ${reason}, exit code ${exitCode}.`)
  failStart('The page stopped before the window had drawn')
  if (state.startWatch.isGood() || state.controller.isRunning()) offerReload(window)
}

const onLoadFailure = ({window, code, description, isMainFrame}) => {
  if (state.isQuitting || !isMainFrame || code === ERR_ABORTED) return
  state.log.write(`The page did not load: ${description} (${code}).`)
  failStart('The page did not load')
  if (state.startWatch.isGood()) offerReload(window)
}

const offerReload = async (window) => {
  if (state.isReloadOffered) return
  state.isReloadOffered = true
  const isRunning = state.controller.isRunning()
  const answer = await ask({message: 'The installer window stopped working.',
    detail: isRunning
      ? 'The work on the box goes on. Leave the installer open and the box on.'
      : 'Click Reload to go back to the start page of the installer.',
    buttons: isRunning ? ['OK'] : ['Reload', 'Close']})
  if (!answer) return
  if (answer === 'Close') return app.quit()
  await Promise.allSettled([state.run])
  state.isReloadOffered = false
  if (window.isDestroyed()) return
  if (isRunning) return offerReload(window)
  loadPage(window)
}

const offerCommandLine = async () => {
  const answer = await ask({message: 'The installer window can’t be drawn on this computer.',
    detail: 'Nothing has changed on the box. An old graphics driver can cause this. Install the newest ' +
      'driver for your graphics card, then open the installer again. You can also install via the ' +
      'command line, with no window.\n\nIf you ask for help, add the newest file from the log folder.',
    buttons: ['Install via the command line', 'Open the log folder', 'Close']})
  if (!answer || state.startWatch.isGood()) return
  if (answer === 'Close') return app.quit()
  if (answer === 'Open the log folder') await openLogFolder()
  else await shell.openExternal(LINKS.command).catch(() => null)
  return offerCommandLine()
}

const ask = async ({message, detail, buttons}) => {
  state.log.write(`Dialog: ${message} [${buttons.join(' / ')}]`)
  const response = testAnswer() ?? (await dialog.showMessageBox({type: 'warning',
    title: 'MightyBox Installer', message, detail, buttons, defaultId: 0,
    cancelId: buttons.length - 1, noLink: true})).response
  if (state.isQuitting) return null
  state.log.write(`Dialog answer: ${buttons[response]}.`)
  return buttons[response]
}

const openLogFolder = () => shell.openPath(state.log.folder)

const tellStrayError = async (error) => {
  if (state.isErrorShown || state.isQuitting) return
  state.isErrorShown = true
  await app.whenReady()
  const isRunning = Boolean(state.controller?.isRunning())
  const hasWindow = Boolean(state.window && !state.window.isDestroyed())
  const answer = await ask({message: 'The installer had an error.',
    detail: `${strayWords(error)}\n\n${strayAdvice({isRunning, hasWindow})}`,
    buttons: ['Copy the details', ...(isRunning ? [] : ['Close the installer']),
      ...(hasWindow ? ['Continue'] : [])]}).catch(() => null)
  if (answer === 'Copy the details') clipboard.writeText(state.log.copyText())
  state.isErrorShown = false
  if (answer === 'Close the installer' || (answer && !hasWindow && !isRunning)) app.quit()
}

const strayAdvice = ({isRunning, hasWindow}) => {
  if (isRunning) return 'The work on the box may still be going on. Leave the installer open and the ' +
    'box on, and watch the steps in the window. If you ask for help, add the details.'
  return hasWindow
    ? 'You can continue. If the installer doesn’t work properly, close it and open it again. ' +
      'If you ask for help, add the details.'
    : 'Open the installer again. If you ask for help, add the details.'
}

const logGraphicsCard = async () => {
  const info = await app.getGPUInfo('basic').catch(() => null)
  const cards = (info?.gpuDevice ?? []).map(({vendorId, deviceId, driverVersion, active}) =>
    [`vendor ${hex(vendorId)}`, `device ${hex(deviceId)}`, driverVersion && `driver ${driverVersion}`,
      active && 'active'].filter(Boolean).join(' '))
  state.log.write(`Graphics cards: ${cards.join('; ') || 'no information'}.`)
}

const hex = (id) => `0x${Number(id ?? 0).toString(16).padStart(4, '0')}`

const logGraphicsStatus = () =>
  state.log.write(`GPU feature status: ${JSON.stringify(app.getGPUFeatureStatus())}`)

const testSetting = (name) => (app.isPackaged ? undefined : process.env[name])

const drawWaitMs = () => Number(testSetting('FREETVBOX_DRAW_WAIT_MS')) || DRAW_WAIT_MS

const testAnswer = () => {
  const answer = testSetting('FREETVBOX_DIALOG_ANSWER')
  return answer ? Number(answer) : null
}

const activeFault = () => {
  const lastRung = Number(testSetting('FREETVBOX_FAULT_LAST_RUNG') ?? GRAPHICS_STEPS.length)
  return state.rung <= lastRung ? testSetting('FREETVBOX_FAULT') : undefined
}

const loadWithFault = ({window, fault}) => {
  const {page = rendererPage, onReady = () => null} = FAULTS[fault]
  const contents = window.webContents
  state.faultReady = new Promise((resolve) => {
    contents.once('dom-ready', () => resolve(window.isDestroyed() || onReady(contents)))
  })
  window.loadFile(page).catch(() => null)
}

const FAULTS = {
  blank: {page: path.join(distDir, 'renderer', 'styles.css'),
    onReady: (contents) => contents.insertCSS('body { display: none }')},
  'one-colour': {onReady: async (contents) => {
    await contents.insertCSS('html, body { background: #0b1117 !important } body > * { opacity: 0 !important }')
    await delay(PICTURE_RETRY_MS)
  }},
  'page-crash': {onReady: (contents) => process.kill(contents.getOSProcessId(), 'SIGKILL')},
  'gpu-crash': {onReady: () =>
    process.kill(app.getAppMetrics().find(({type}) => type === 'GPU').pid, 'SIGKILL')},
  'no-page': {page: path.join(distDir, 'renderer', 'missing.html')}
}

const repairInstallFolderAccess = () => {
  if (process.platform !== 'win32' || !app.isPackaged) return
  const record = createInstallAccessRecord({folder: app.getPath('userData'),
    electronVersion: process.versions.electron})
  if (record.alreadyRepaired()) return
  record.markRepaired()
  const {ok} = grantSandboxReadAccess(path.dirname(process.execPath))
  state.log.write(ok ? 'Gave sandboxed processes read access to the install folder.'
    : 'Sandboxed processes got no read access to the install folder.')
}

const registerIpc = (controller) => {
  handle('app:info', async () => ({version: APP_VERSION, platform: process.platform,
    folder: shownFolder(), fake: usesFakeBox()}))
  handle('window:drawn', onDrawn)
  handle('boxes:find', () => controller.findBoxes())
  handle('boxes:connect', ({address}) => controller.connect({address}))
  handle('boxes:nearby', () => controller.hasNearbyBox())
  handle('address:leftover', () => controller.leftoverAddress())
  handle('boxes:reach', ({address, isReachable}) => controller.reach({address,
    isReachable: isReachable === true}))
  handle('boxes:find-hidden', () => controller.findHidden())
  handle('boxes:cancel-reach', async () => controller.cancelReach())
  handle('box:check', ({host}) => controller.checkBox({host: String(host ?? '')}))
  handle('box:fetch', ({host, mac}) => controller.goBackToFetch({host: String(host ?? ''),
    mac: textOrNull(mac)}))
  handle('box:facts', ({host, mac, mayAsk}) => controller.readFacts({host: String(host ?? ''),
    mac: textOrNull(mac), mayAsk: mayAsk === true}))
  handle('report:read', ({host, mac}) => controller.readReport({host: String(host ?? ''),
    mac: textOrNull(mac)}))
  handle('report:copy', async () => controller.copyReport())
  handle('report:save', async () => controller.saveReport({file: await pickReportFile()}))
  handle('boxes:returned', ({macs}) => controller.cleanUpReturned({
    macs: Array.isArray(macs) ? macs.filter((mac) => typeof mac === 'string') : []}))
  handle('backup:choose', async () => controller.chooseBackup({file: await pickBackupFile()}))
  handle('kept:delete', ({host, mac}) => controller.deleteKept({host: String(host ?? ''),
    mac: textOrNull(mac)}))
  handle('run:start', async (args) => {
    const run = runArgs(args)
    state.run = runWithBlocker(() => controller.run(run))
    const reply = await state.run
    callBack(finishNotice({action: run.action, reply}))
    return reply
  })
  handle('run:stop-waiting', async () => controller.stopWaiting())
  handle('prompt:answer', ({id, answer}) => controller.answerPrompt({id: Number(id), answer}))
  handle('details:copy', async ({hasResult}) => {
    controller.details({hasResult: hasResult === true})
    return {}
  })
  handle('log:post', async () => {
    const address = state.log.postAddress()
    if (!address.startsWith(NEW_DISCUSSION)) return {error: 'unknown-link'}
    controller.details()
    await shell.openExternal(address)
    return {}
  })
  handle('log:note', async (seen) => {
    noteInLog(seen)
    return {}
  })
  handle('link:open', async ({name}) => {
    const url = Object.hasOwn(LINKS, name) ? LINKS[name] : null
    if (!url) return {error: 'unknown-link'}
    await shell.openExternal(url)
    return {}
  })
  handle('app:quit', async () => {
    app.quit()
    return {}
  })
}

const WORKFLOWS = {begin: 'install', manage: 'manage'}

const noteInLog = ({screen, action, choice}) => {
  if (Object.hasOwn(WORKFLOWS, action)) state.log.chooseWorkflow(WORKFLOWS[action])
  if (ownName(screen)) state.log.note(`screen ${screen}`)
  if (ownName(action)) state.log.note(`chose ${[action, ownName(choice)].filter(Boolean).join(' ')}`)
}

const callBack = (notice) => {
  if (!notice || !state.window || state.window.isDestroyed() || state.window.isFocused()) return
  state.window.flashFrame(true)
  if (!Notification.isSupported()) return
  state.notification = new Notification(notice)
  state.notification.on('click', focusWindow)
  state.notification.show()
}

const pickBackupFile = async () => {
  const {canceled, filePaths} = await dialog.showOpenDialog(state.window, {
    title: 'Choose a backup file', properties: ['openFile'],
    filters: [{name: 'MightyBox backup', extensions: ['json']}]})
  return canceled ? null : filePaths[0]
}

const pickReportFile = async () => {
  const folder = ['documents', 'desktop', 'home'].map((name) => app.getPath(name)).find((place) => fs.existsSync(place))
  const {canceled, filePath} = await dialog.showSaveDialog(state.window, {title: 'Save the report',
    defaultPath: path.join(folder ?? os.homedir(), 'freetvbox-report.txt'),
    filters: [{name: 'Text file', extensions: ['txt']}]})
  return canceled ? null : filePath
}

const shownFolder = () => {
  const home = os.homedir()
  const folder = path.dirname(state.log.folder)
  return process.platform !== 'win32' && folder.startsWith(`${home}/`)
    ? folder.replace(home, '~')
    : folder
}

const textOrNull = (value) => (typeof value === 'string' ? value : null)

const runArgs = ({host, mac, action, keep, answers, level, typed, checkAgain, isCarryingOn}) => ({
  host: String(host ?? ''),
  mac: textOrNull(mac),
  action: String(action ?? ''),
  keep: keep !== false,
  level: textOrNull(level),
  typed: textOrNull(typed),
  checkAgain: checkAgain === true,
  isCarryingOn: isCarryingOn === true,
  answers: answers && typeof answers === 'object' ? answers : {}
})

const runWithBlocker = async (action) => {
  state.blocker = powerSaveBlocker.start('prevent-app-suspension')
  try {
    return await action()
  } finally {
    powerSaveBlocker.stop(state.blocker)
    state.blocker = null
  }
}

const confirmCloseDuringRun = async ({event, window, controller}) => {
  if (!controller.isRunning() || state.closingAfterRun) return
  event.preventDefault()
  state.isQuitting = false
  const {response} = await dialog.showMessageBox(window, {
    type: 'warning',
    buttons: ['Keep going', 'Close anyway'],
    defaultId: 0,
    cancelId: 0,
    ...closeWarning({action: controller.runningAction(), index: controller.runningStep(),
      isOnSshPage: controller.isOnSshPage(), signalPage: controller.signalPage()})
  })
  if (response !== 1) return
  state.closingAfterRun = true
  window.close()
}

const closeWarning = ({action, index, isOnSshPage, signalPage}) => {
  if (signalPage) return signalCloseWords({action, page: signalPage})
  if (isOnSshPage) return sshCloseWords({action})
  if (action === 'back-to-fetch') {
    return {message: 'The installer is still working on the box.',
      detail: 'It sets the box to start the Fetch software. That takes less than a minute.'}
  }
  if (['drive', 'erase-drive'].includes(action)) {
    return {message: 'The hard drive set-up is still running.',
      detail: 'If you close now, the box can still finish it. Leave the box on for 5 minutes, ' +
        'then open the installer and start again.'}
  }
  if (['uninstall', 'finish', 'follow'].includes(action)) {
    return {message: 'The uninstall is still running.',
      detail: 'If you close now, the saved password for the box stays on this computer. To check on the ' +
        `box later, open the installer and choose “${REPAIR_LABEL}”.`}
  }
  if (action === 'clear-fetch') {
    return {message: 'The old Fetch recordings are still being deleted.',
      detail: 'If you close now, the box can still delete the rest. Leave the box on.'}
  }
  if (action === 'bring-in') {
    return {message: 'Your recordings and settings are still coming in.',
      detail: 'If you close now, some can be left on the hard drive. To bring them in, open the ' +
        `installer and choose “${REPAIR_LABEL}”.`}
  }
  return closeWords({action, index})
}

const handle = (channel, handler) => {
  ipcMain.handle(channel, async (event, args = {}) => {
    if (!isTrustedSender(event)) throw new Error('Untrusted sender')
    return handler(typeof args === 'object' && args !== null ? args : {})
  })
}

const isTrustedSender = (event) =>
  comparableUrl(event.senderFrame?.url ?? '') === comparableUrl(rendererUrl)

const comparableUrl = (url) => {
  const withoutQuery = decodeURI(url.split(/[?#]/)[0])
  return process.platform === 'win32' ? withoutQuery.toLowerCase() : withoutQuery
}

const send = (channel, payload) => {
  if (!state.window || state.window.isDestroyed() || state.window.webContents.isCrashed()) return
  state.window.webContents.send(channel, payload)
}

const focusWindow = () => {
  if (!state.window || state.window.isDestroyed()) return
  if (state.window.isMinimized()) state.window.restore()
  state.window.focus()
}

const lockDownContents = (contents) => {
  contents.on('will-navigate', (event) => event.preventDefault())
  contents.on('will-attach-webview', (event) => event.preventDefault())
  contents.setWindowOpenHandler(() => ({action: 'deny'}))
}

const blockRemoteRequests = () => {
  session.defaultSession.setPermissionRequestHandler((_contents, _permission, callback) =>
    callback(false))
  session.defaultSession.setPermissionCheckHandler(() => false)
  session.defaultSession.webRequest.onBeforeRequest(
    {urls: ['http://*/*', 'https://*/*', 'ws://*/*', 'wss://*/*']},
    (_details, callback) => callback({cancel: true})
  )
}

const buildMenu = () => Menu.buildFromTemplate([
  ...(process.platform === 'darwin' ? [{role: 'appMenu'}] : [{role: 'fileMenu'}]),
  {role: 'editMenu'},
  {role: 'windowMenu'},
  {role: 'help', submenu: [
    {label: 'Install guide', click: () => shell.openExternal(LINKS.help)},
    {label: 'Open the log folder', click: openLogFolder}
  ]}
])

await main()
