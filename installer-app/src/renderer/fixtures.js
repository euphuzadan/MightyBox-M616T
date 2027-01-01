import {CONNECTING, DARK_TV, findQuestion, LOOKING, reachFailure, secondAddressQuestion,
  SEVERAL_BOXES}
  from '../../../installer/src/reach-words.js'
import {answersFor} from '../../../installer/src/source-choice.js'
import {cameBackOf} from '../../../installer/src/came-back.js'
import {PACKAGES_NOT_UPDATED} from '../../../installer/src/finish-words.js'
import {reportText} from '../../../installer/src/report-text.js'
import {describeFailure} from '../advice.js'
import {NO_REPLY, OTHER_COMPUTER, describeReportFailure} from '../report-words.js'
import {DRIVE_STEPS} from './views.js'
import {NO_SIGNAL, noSignalPage} from '../../../installer/src/no-signal-words.js'
import {NO_CHANNELS_YET, SCAN_THEN_NEXT, withoutTvLines} from '../../../installer/src/scan-words.js'
import {REMOVE_QUESTION, removePrompt, removedAdvice, REMOVED_MESSAGE, sshStopPage}
  from '../../../installer/src/ssh-words.js'
import {guiAdvice, nameButton, nameTryAgain} from '../advice.js'
import {clearProblem, otherFetchLine} from '../../../installer/src/clear-fetch-words.js'
import {ERASE_PHASES} from '../../../installer/src/phases.js'
import {PROBLEMS, dataLine, driveName, eraseAdvice, eraseWarning, eraseWordFor, isDoubtful}
  from '../../../installer/src/drive-words.js'

const installSteps = ['Get ready', 'Find the box', 'Confirm', 'Install', 'Done']
const installedSteps = ['Find the box', 'Choose', 'Run', 'Done']
const version = '1.0.0'

const serviceModeBox = {
  kind: 'service-mode', host: '192.168.1.40', network: 'Ethernet', mac: null, action: 'install'
}

const otherDevice = {...serviceModeBox, host: '192.168.1.7', isOther: true}

const installedBox = {
  kind: 'installed', host: '192.168.1.52', network: 'Wi-Fi', mac: '0C:56:5C:00:00:52',
  version: '0.104.0', action: 'update'
}

const phaseTitles = ['Check the box', 'Copy Freetvbox to the box', 'Restart the box',
  'Set up the recorder', 'Find TV channels', 'Record a 30-second test',
  'Bring in your recordings and settings', 'Restart and check']

const phasesAt = ({done, current, status, ...extra}) => phaseTitles.map((title, index) => {
  if (index < done) return {title, status: 'done'}
  if (index === current) return {title, status, ...extra}
  return {title, status: 'waiting'}
})

const fetchSource = {recordings: 32, series: 14, favourites: 19, hasSettings: true,
  hasParentalLock: true}
const lastInstall = {recordings: 12, savedOn: '21 December 2026, 9:40 pm',
  savedAt: Date.parse('2026-12-21T10:40:00Z'), isOnComputer: false, hasSettings: true, isRest: false}
const olderFile = {name: 'freetvbox-backup-2026-12-14.json', savedOn: '14 December 2026, 8:15 pm',
  savedAt: Date.parse('2026-12-14T09:15:00Z')}
const newerFile = {name: 'freetvbox-backup-2026-12-23.json', savedOn: '23 December 2026, 6:05 pm',
  savedAt: Date.parse('2026-12-23T07:05:00Z')}
const noSources = {lastInstall: null, fetch: null, file: null, isUnread: false, isInstalled: false}
const allSources = {...noSources, lastInstall, fetch: fetchSource}
const twoInstalls = {...allSources, lastInstall: {...lastInstall, earlier: [{id: '202611020915',
  savedOn: '2 November 2026, 8:15 pm', savedAt: Date.parse('2026-11-02T09:15:00Z'),
  isOnComputer: false, hasSettings: true, isRest: false}]}}
const installRun = {screen: 'progress', steps: installSteps, step: 4, version, running: true,
  action: 'install'}

const channelsFound = {secondsInPhase: 200, event: {kind: 'channels', index: 4, done: 3, total: 5,
  channels: ['ABC TV', 'ABC Kids', 'SBS ONE', 'Example TV HD']}}

const notBackWords = 'Switch the box off and on: it then boots with its original settings. ' +
  'Run install again, or "freetvbox doctor" to collect details.'

const failureOf = (error, advice) => {
  const {message, advice: text} = describeFailure(Object.assign(error, {advice}))
  return {error: message, advice: text}
}


const confirmScreen = {
  screen: 'confirm', steps: installSteps, step: 3, version,
  box: serviceModeBox,
  facts: {
    model: 'Fetch Mighty (M616T)', factoryVersion: '1.0.1832', tested: true, tuners: 4,
    freeGb: 812, sizeGb: 931, oldRecordings: 32, canGoBack: true
  },
  sources: allSources, source: 'last-install', answers: {}
}

const olderBoxScreen = {screen: 'older-box', steps: installSteps, step: 2, version,
  box: {...serviceModeBox, mac: '02:00:00:00:00:40', isOlder: true}}

const olderBoxFiles = {...olderBoxScreen,
  box: {...olderBoxScreen.box, hasFiles: true}}

const olderBoxPhoenix = {...olderBoxScreen, box: {...olderBoxScreen.box, isPhoenix: true}}

const olderBoxStopped = {...olderBoxScreen, notice: {kind: 'error',
  title: 'The installer couldn\'t confirm that the box will start the Fetch software.',
  text: 'Switch the box off and on at the wall. If the TV then shows the Service Mode screen, click Back and search again.'}}

const olderBoxChanged = {...olderBoxScreen, notice: {kind: 'error', mustStayOn: true, hasLog: true,
  title: 'The installer couldn\'t confirm that the box will start the Fetch software.',
  text: 'Leave the box on. Don\'t switch it off at the wall. To get help, click “Copy the details for a bug report” and add them to a bug report.'}}

const olderBoxHadSetting = {...olderBoxScreen, box: {...olderBoxScreen.box, hadSetting: true}}

const olderBoxStick = {...olderBoxPhoenix, notice: {kind: 'error', title: 'The PhoenixDVR USB stick is in the box.',
  text: 'Nothing was changed. Take the stick out of the box, switch the box off and on at the wall, then try again.'}}

const emptyDrive = {...confirmScreen, steps: DRIVE_STEPS, step: 4, source: 'fresh',
  facts: {...confirmScreen.facts, freeGb: 931, oldRecordings: 0}, sources: noSources,
  notice: {kind: 'good', title: 'The hard drive is ready.'}}

const acrossOf = ({sources, source, ticks, kept = {brought: false}, done, plan, channels = 34}) =>
  cameBackOf({channels, across: {sources, answers: answersFor({sources, source, ticks}),
    file: {brought: false}, kept, fetch: {
      done: {recordings: 0, notMoved: 0, series: 0, favourites: 0, settings: 0, parental: 0, ...done},
      plan: {series: [], favourites: [], parental: null, ...plan}}}})

const doneScreen = {
  screen: 'done', steps: installSteps, step: 5, version,
  result: {webApp: 'http://192.168.1.41/', remoteLearnt: true, welcomeWaits: true,
    wifiAddress: '192.168.1.41',
    address: '192.168.1.40', channels: 34, autoPicks: [],
    across: acrossOf({sources: {...noSources, fetch: fetchSource}, source: 'fetch',
      done: {recordings: 32, series: 14, favourites: 19, settings: 1, parental: 1}})}
}

const reinstalled = acrossOf({sources: allSources, source: 'last-install',
  kept: {brought: true, settings: true, recordings: 12, favourites: 16, rules: 9}, done: {recordings: 32}})

const drivePhases = ['Check again that the hard drive is empty', 'Set up the hard drive',
  'Write and read a test file']

const driveScreen = {screen: 'empty-drive', steps: DRIVE_STEPS, step: 3, version,
  box: serviceModeBox, driveTicked: true,
  drive: {name: 'WDC WD10EURX-63U, 1 TB', isBig: false, isUnfinished: false}}

const driveProgress = {screen: 'progress', steps: DRIVE_STEPS, step: 3, version, action: 'drive'}

const usedDrive = ({model = 'ST1000DM010-2EP102', sectors = '1953525168', isBig = false, kinds = [],
  hasFetchTrace = false, isCut = false}) => {
  const found = {kinds, hasFetchTrace, isCut}
  return {screen: 'used-drive', steps: DRIVE_STEPS, step: 3, version, box: serviceModeBox, typed: '',
    drive: {name: driveName({model, sectors}), isBig, isUnfinished: false, erase: {
      word: eraseWordFor(found), contents: dataLine(found), warning: eraseWarning(found),
      advice: eraseAdvice(found),
      isDoubtful: isDoubtful(found), isCut}}}
}

const eraseProgress = {...driveProgress, action: 'erase-drive'}

const driveRefused = ([title, advice]) => ({screen: 'find-the-box', steps: installSteps, step: 2,
  version, searching: false, boxes: [{...serviceModeBox, problem: 'Can’t use this hard drive'}],
  chosen: serviceModeBox.host,
  notice: {kind: 'error', title, text: guiAdvice(advice), hasGuide: true,
    hasDiscussion: true}})

const serviceModeAddress = '10.204.236.90'

const findScreen = {
  screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false, boxes: [],
  chosen: null, address: serviceModeAddress
}

const questionOn = (platform) => ({...findScreen, checking: true, reaching: 'connecting',
  prompt: {id: 4, kind: 'confirm', ...secondAddressQuestion(platform)}})

const cardInWay = {name: 'Ethernet', address: '10.0.0.5', netmask: '255.255.255.0',
  platform: 'win32'}

const reachFailed = (reason, kind = 'error', details = {}) => {
  const {message, advice} = describeFailure(
    reachFailure({...details, reason, host: serviceModeAddress}))
  return {...findScreen, addressNotice: {kind, title: message,
    text: nameTryAgain({text: advice, label: 'Connect'}), hasLog: kind === 'error'}}
}

const hiddenFailed = (reason, kind = 'error', details = {}) => {
  const {message, advice} = describeFailure(reachFailure({...details, reason, isHidden: true}))
  return {...findScreen, address: '', isNearby: true, hiddenNotice: {kind, title: message, hasLog: kind === 'error',
    text: nameTryAgain({text: advice, label: DARK_TV.button})}}
}

const sameBox = {...installedBox, version, action: 'repair'}

const laterSources = {...allSources, isLater: true, isInstalled: true,
  fetch: {...fetchSource, ownFavourites: 12}}

const boxFacts = {signedIn: true, canFinish: true, recordings: 14, kept: {recordings: 12, hasSettings: true},
  sources: laterSources, summary: 'Still on the hard drive: 12 Freetvbox recordings, settings from ' +
    'your last install, 32 Fetch recordings and your Fetch settings.'}

const fetchFiles = {recordings: 560, files: 1680, bytes: 707 * 1024 ** 3, staysBytes: 189 * 1024 ** 3, freeKb: 33 * 1024 ** 2,
  sizeKb: 931 * 1024 ** 2}

const clearFacts = {...boxFacts, kept: {recordings: 0, hasSettings: false}, fetchFiles,
  sources: {...laterSources, lastInstall: null, fetch: {...fetchSource, ownFavourites: 12}},
  summary: 'Still on the hard drive: 32 Fetch recordings and your Fetch settings.'}

const clearScreen = {screen: 'clear-fetch', steps: installedSteps, step: 2, version, box: sameBox,
  chosen: 'clear-fetch', boxFacts: clearFacts, typed: ''}

const clearProgress = {screen: 'progress', steps: installedSteps, step: 3, version, box: sameBox,
  chosen: 'clear-fetch', action: 'clear-fetch'}

const sampleReport = {host: '192.168.1.52', collected: '2026-12-29T01:15:00.000Z', freetvbox: version,
  box: {mac: '********', version: 'Version 1.0.1832 -- Thu May 18 10:33:43 CST 2017', tuners: 4, installed: true},
  storage: {ok: true, device: '/dev/sda1', sizeGb: 931, usedGb: 119, freeGb: 812},
  'boot.log': 'STAGE network uptime=3\nSTAGE data uptime=6\nBOOT_HOOK done uptime=8'}

const reportScreen = {screen: 'report', steps: installedSteps, step: 4, version, box: sameBox,
  chosen: 'report', report: {text: reportText({report: sampleReport})}}

const reportError = (reportStop) => describeReportFailure({reportStop})

const bringInScreen = {screen: 'bring-in', steps: installedSteps, step: 2, version, box: sameBox,
  chosen: 'bring-in', sources: laterSources, source: 'fresh', answers: {'import-favourites': false}}

const uninstallTitles = ['Check the box', 'Get the box ready', 'Restart the box',
  'Uninstall Freetvbox', 'Start the Fetch software']

const uninstallProgress = ({done, detail}) => ({
  screen: 'progress', steps: installedSteps, step: 3, version, running: true, action: 'uninstall',
  phases: uninstallTitles.map((title, index) => ({title,
    status: index < done ? 'done' : index === done ? 'running' : 'waiting',
    ...(index === done && {detail})}))
})

const uninstalledScreen = ({level, loginDeleted = true, settingsKept = true, filesStay = false}) => ({
  screen: 'uninstalled', steps: installedSteps, step: 5, version, platform: 'darwin',
  folder: '~/.config/freetvbox',
  result: {outcome: 'fetch', level, filesStay, computer: {loginDeleted, artDeleted: true, settingsKept}}
})

const sshStopped = (page) => ({...installRun, phases: phasesAt({done: 5, current: 5, status: 'running'}),
  prompt: {id: 9, kind: 'ssh-stop'}, sshStop: {stage: 'asking', page: sshStopPage(page)}})

const askedWithoutSignal = (facts) => ({...installRun,
  phases: phasesAt({done: 4, current: 4, status: 'running'}),
  prompt: {id: 11, kind: NO_SIGNAL, page: noSignalPage({channels: 0, ...facts})}})

const doneWithoutTv = (facts) => ({screen: 'done', steps: installSteps, step: 5, version, action: 'install',
  result: {address: '192.0.2.40', wifiAddress: '192.0.2.41', webApp: 'http://192.0.2.41/', remoteLearnt: true,
    welcomeWaits: true, channels: 0, across: null, autoPicks: [], isWithoutTv: true,
    withoutTv: withoutTvLines({isWithoutTv: true, ...facts})}})

export const fixtures = {
  'no-signal': askedWithoutSignal({waitsForImport: true}),
  'no-signal-trial': askedWithoutSignal({isTrial: true, waitsForImport: true}),
  'no-signal-repair': {...askedWithoutSignal({channels: 34}), action: 'repair'},
  'progress-without-tv': {...installRun, skipsTv: true, phases: phasesAt({done: 3, current: 3, status: 'running',
    detail: 'Downloading the recorder'}), live: {secondsInPhase: 135, quietSeconds: 41}},
  'no-signal-steps': {...installRun, showSteps: true, phases: phasesAt({done: 7, current: 7, status: 'running'})
    .map((phase, index) => [5, 6].includes(index) ? {...phase, status: 'skipped'} : phase)},
  'progress-without-tv-steps': {...installRun, skipsTv: true, showSteps: true,
    phases: phasesAt({done: 3, current: 3, status: 'running', detail: 'Downloading the recorder'})},
  'progress-stopped-steps': {...installRun, running: false, failed: true, showSteps: true,
    phases: phasesAt({done: 7, current: 7, status: 'failed', ...failureOf(new Error('The box is not back.'), notBackWords)})},
  'done-without-tv-file': doneWithoutTv({waitsForImport: true, recordingsWait: true, fileWaits: true}),
  'done-without-tv': doneWithoutTv({waitsForImport: true}),
  'done-without-tv-trial': doneWithoutTv({needsTvTest: true}),
  start: {screen: 'start', steps: installSteps, step: 1, version},
  'before-you-start': {screen: 'before-you-start', steps: installSteps, step: 1, version},
  'before-you-start-ticked': {screen: 'before-you-start', steps: installSteps, step: 1, version,
    ownershipTicked: true},
  'service-mode': {screen: 'service-mode', steps: installSteps, step: 1, version},
  'service-mode-numbers': {screen: 'service-mode', steps: installSteps, step: 1, version,
    remote: 'numbers'},
  'service-mode-123': {screen: 'service-mode', steps: installSteps, step: 1, version,
    remote: 'button-123'},
  'find-the-box': {
    screen: 'find-the-box', steps: installSteps, step: 2, version,
    searching: false, boxes: [serviceModeBox, installedBox], chosen: serviceModeBox.host
  },
  'find-another-device': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false,
    boxes: [serviceModeBox, otherDevice], chosen: otherDevice.host
  },
  'find-no-reply': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false,
    boxes: [{...serviceModeBox, isHung: true}], chosen: serviceModeBox.host
  },
  'find-no-reply-again': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false,
    boxes: [{...serviceModeBox, isHung: true, hasTriedAgain: true}], chosen: serviceModeBox.host
  },
  'find-only-another-device': {...findScreen, address: '', platform: 'darwin', boxes: [otherDevice]},
  'find-unfinished': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false,
    boxes: ['stopped', 'running', 'waiting'].map((uninstall, index) => ({kind: 'unfinished', uninstall,
      host: `192.168.1.${60 + index}`, network: 'Ethernet', mac: null, action: 'finish'})),
    chosen: '192.168.1.60'
  },
  'no-box': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, searching: false, boxes: [],
    chosen: null, address: '192.168.1.44',
    addressNotice: {kind: 'error', title: 'No reply from `192.168.1.44`.',
      text: 'Check the address on the TV and that the box has its network cable in. ' +
        'Then click Connect again.'}
  },
  'find-searching': {...findScreen, address: '', searching: true},
  'find-nothing': {...findScreen, address: '', platform: 'darwin'},
  'reach-nearby': {...findScreen, address: '', isNearby: true},
  'hidden-question': {...findScreen, address: '', isNearby: true, checking: true, isFinding: true,
    reaching: 'connecting', prompt: {id: 5, kind: 'confirm', ...findQuestion('win32')}},
  'hidden-looking': {...findScreen, address: '', isNearby: true, checking: true, isFinding: true,
    reaching: 'connecting', connecting: LOOKING},
  'hidden-no-reply': hiddenFailed('hidden-no-reply'),
  'hidden-not-here': {...hiddenFailed('hidden-not-here'), isNearby: false},
  'hidden-in-use': hiddenFailed('address-in-use'),
  'hidden-vpn': hiddenFailed('vpn'),
  'hidden-wide': hiddenFailed('wide-network', 'error', cardInWay),
  'hidden-own-address': hiddenFailed('own-address', 'error', {...cardInWay, address: '10.0.0.88'}),
  'hidden-cancelled': hiddenFailed('cancelled', 'plain'),
  'hidden-two-boxes': {...findScreen, address: '', chosen: '192.168.1.57', boxes: [
    {...serviceModeBox, host: '192.168.1.57', mac: '0c:56:5c:00:1a:2b'},
    {...serviceModeBox, host: '192.168.1.58', mac: '0c:56:5c:00:3c:4d'}],
  notice: {kind: 'plain', title: SEVERAL_BOXES.message, text: SEVERAL_BOXES.advice}},
  'reach-another': {...findScreen, address: '', boxes: [serviceModeBox, installedBox], chosen: serviceModeBox.host,
    isAddressOpen: true},
  'reach-leftover': {...findScreen, address: '', boxes: [serviceModeBox],
    chosen: serviceModeBox.host, leftoverAddress: '10.204.236.91', platform: 'win32'},
  'reach-question': questionOn('darwin'),
  'reach-question-windows': questionOn('win32'),
  'reach-connecting': {...findScreen, checking: true, reaching: 'connecting', connecting: CONNECTING,
    isNearby: true},
  'reach-cancelling': {...findScreen, checking: true, reaching: 'cancelling', isNearby: true},
  'reach-stopped': {...findScreen, addressNotice: {kind: 'plain',
    title: 'You cancelled the connection. The network change is undone.',
    text: 'Click Connect to try again.'}},
  'find-checking': {screen: 'find-the-box', steps: installSteps, step: 2, version, checking: true,
    boxes: [serviceModeBox, installedBox], chosen: serviceModeBox.host},
  'reach-cancelled': reachFailed('cancelled', 'plain'),
  'reach-no-reply': reachFailed('no-reply'),
  'reach-not-here': reachFailed('not-here'),
  'reach-no-lease': reachFailed('no-lease'),
  'reach-overlaps': reachFailed('overlaps'),
  'reach-own-address': reachFailed('own-address', 'error', {...cardInWay, address: '10.0.0.77'}),
  'reach-other-card': reachFailed('other-card', 'error', {...cardInWay, isConnected: true}),
  'reach-address-taken': reachFailed('address-taken', 'error', cardInWay),
  'reach-refused': reachFailed('refused'),
  confirm: confirmScreen,
  'confirm-two-installs': {...confirmScreen, sources: twoInstalls},
  'confirm-earlier-install': {...confirmScreen, sources: twoInstalls, source: 'earlier-202611020915'},
  'confirm-fetch': {...confirmScreen, source: 'fetch'},
  'confirm-fetch-no-lock': {...confirmScreen, source: 'fetch', answers: {'import-parental': false}},
  'confirm-no-file': {...confirmScreen, source: 'file'},
  'confirm-file': {...confirmScreen, source: 'file', sources: {...allSources, file: newerFile}},
  'confirm-file-older': {...confirmScreen, source: 'file',
    sources: {...allSources, file: olderFile}},
  'confirm-fresh': {...confirmScreen, source: 'fresh'},
  'confirm-computer': {...confirmScreen,
    sources: {...allSources, lastInstall: {...lastInstall, recordings: 0, isOnComputer: true}}},
  'confirm-computer-fresh': {...confirmScreen, source: 'fresh',
    sources: {...allSources, lastInstall: {...lastInstall, recordings: 0, isOnComputer: true}}},
  'confirm-first': {...confirmScreen, source: 'fetch', sources: {...noSources, fetch: fetchSource}},
  'confirm-first-file': {...confirmScreen, source: 'file',
    sources: {...noSources, fetch: fetchSource, file: newerFile}},
  'confirm-without-tv': {...confirmScreen, source: 'fetch', withoutTv: true, sources: {...noSources, fetch: fetchSource}},
  'confirm-without-tv-trial': {...confirmScreen, source: 'fetch', withoutTv: true,
    sources: {...noSources, fetch: fetchSource},
    facts: {...confirmScreen.facts, trial: true, tested: false, factoryVersion: '1.0.1790'}},
  'confirm-way-back-failed': {...confirmScreen, source: 'fetch', sources: {...noSources, fetch: fetchSource},
    notice: olderBoxStopped.notice},
  'confirm-way-back-failed-kept': {...confirmScreen, withoutTv: true, notice: olderBoxStopped.notice},
  'confirm-way-back-changed': {...confirmScreen, notice: olderBoxChanged.notice},
  'confirm-bad-file': {...confirmScreen, notice: {kind: 'error', isAboutFile: true,
    title: 'That file is not a Freetvbox backup.', text: 'Choose a file whose name starts with freetvbox-backup.'}},
  'confirm-without-tv-nothing': {...confirmScreen, source: 'fresh', withoutTv: true, sources: noSources},
  'confirm-without-tv-file': {...confirmScreen, source: 'file', withoutTv: true,
    sources: {...noSources, fetch: fetchSource, file: newerFile}},
  'confirm-without-tv-installs': {...confirmScreen, withoutTv: true, sources: twoInstalls},
  'confirm-trial': {...confirmScreen, source: 'fetch', sources: {...noSources, fetch: fetchSource},
    facts: {...confirmScreen.facts, trial: true, tested: false, factoryVersion: '1.0.1790'}},
  'confirm-has-channels': {...confirmScreen, source: 'fresh',
    sources: {...noSources, isInstalled: true, hasChannels: true, fetch: fetchSource}},
  'confirm-unread': {...confirmScreen, source: 'fresh', sources: {...noSources, isUnread: true}},
  'confirm-fetch-unread-without-tv': {...confirmScreen, source: 'fresh', withoutTv: true,
    sources: {...noSources, isFetchUnread: true}},
  'confirm-fetch-part-unread': {...confirmScreen, source: 'fetch',
    sources: {...noSources, fetch: fetchSource, isFetchUnread: true}},
  'confirm-part-unread': {...confirmScreen, sources: {...allSources, isUnread: true}},
  'confirm-part-unread-without-tv': {...confirmScreen, withoutTv: true, sources: {...allSources, isUnread: true}},
  'confirm-fetch-unread': {...confirmScreen, source: 'fresh', sources: {...noSources, isFetchUnread: true}},
  'confirm-phoenix': {...confirmScreen, facts: {...confirmScreen.facts,
    phoenixNotice: 'PhoenixDVR files are on the hard drive. The install leaves them there. ' +
      'Keep the PhoenixDVR USB stick out of the box.'}},
  'confirm-no-return': {...confirmScreen, facts: {...confirmScreen.facts, canGoBack: false}},
  'confirm-going-back': {...confirmScreen, goingBack: true},
  'older-box': olderBoxScreen,
  'older-box-files': olderBoxFiles,
  'older-box-phoenix': olderBoxPhoenix,
  'older-box-phoenix-files': {...olderBoxPhoenix, box: {...olderBoxPhoenix.box, hasFiles: true}},
  'older-box-going-back': {...olderBoxScreen, goingBack: true},
  'older-box-failed': olderBoxStopped,
  'older-box-changed': olderBoxChanged,
  'older-box-stick': olderBoxStick,
  'older-box-had-setting': olderBoxHadSetting,
  'older-box-back': {...olderBoxScreen, screen: 'back-to-fetch'},
  'back-to-fetch-files-stay': {...olderBoxScreen, screen: 'back-to-fetch', filesStay: true},
  'back-to-fetch': {screen: 'back-to-fetch', steps: installSteps, step: 3, version},
  'drive-reading': {screen: 'find-the-box', steps: installSteps, step: 2, version, checking: true,
    boxes: [serviceModeBox], chosen: serviceModeBox.host,
    connecting: 'Reading the hard drive to see if anything is on it. This can take a few minutes.'},
  'empty-drive': driveScreen,
  'empty-drive-big': {...driveScreen, driveTicked: false,
    drive: {...driveScreen.drive, name: 'WDC WD20EURX-64H, 2 TB', isBig: true}},
  'empty-drive-unfinished': {...driveScreen, driveTicked: false,
    drive: {...driveScreen.drive, isUnfinished: true}},
  'used-drive': usedDrive({kinds: ['windows']}),
  'used-drive-typed': {...usedDrive({kinds: ['windows']}), typed: 'erase'},
  'used-drive-unknown': usedDrive({}),
  'used-drive-fetch': usedDrive({model: 'WDC WD10EURX-63U', kinds: ['windows'], hasFetchTrace: true}),
  'used-drive-cut': usedDrive({isCut: true}),
  'used-drive-big': usedDrive({model: 'WDC WD20EURX-64H', sectors: '3907029168', kinds: ['linux'],
    isBig: true}),
  'drive-keep': driveRefused(PROBLEMS['keep-drive']),
  'erase-progress': {...eraseProgress, running: true, phases: ERASE_PHASES.map((title, index) =>
    ({title, status: ['done', 'running', 'waiting', 'waiting'][index]}))},
  'erase-failed': {...eraseProgress, failed: true, phases: ERASE_PHASES.map((title, index) =>
    ({title, status: ['done', 'failed', 'waiting', 'waiting'][index], ...(index === 1 && {
      error: PROBLEMS['write-failed'][0], advice: nameButton({buttons: ['Search again'],
        text: guiAdvice(PROBLEMS['write-failed'][1])})})}))},
  'erase-ready': {...emptyDrive, notice: {kind: 'good', title: 'The hard drive is erased and ready.'}},
  'drive-progress': {...driveProgress, running: true, phases: drivePhases.map((title, index) =>
    ({title, status: ['done', 'running', 'waiting'][index]}))},
  'drive-failed': {...driveProgress, failed: true, phases: drivePhases.map((title, index) =>
    ({title, status: ['done', 'failed', 'waiting'][index], ...(index === 1 && {
      error: 'The hard drive couldn\'t be formatted.', advice: 'The drive isn\'t ready yet. ' +
        'Switch the box off and on at the wall and put it in Service Mode again. Then click ' +
        'Search again.'})}))},
  'drive-ready': emptyDrive,
  'drive-ready-file': {...emptyDrive, notice: null, source: 'file',
    sources: {...noSources, file: newerFile}},
  'phoenix-stick': {
    screen: 'find-the-box', steps: installSteps, step: 2, version, checking: true,
    searching: false, boxes: [serviceModeBox], chosen: serviceModeBox.host,
    prompt: {id: 1, kind: 'confirm', title: 'Take the PhoenixDVR USB stick out',
      detail: 'With this stick in the box, PhoenixDVR starts at the next restart, and the ' +
        'install can\'t finish. Choose Stop, take the stick out, then try again. If this is ' +
        'not a PhoenixDVR stick, choose Install anyway.',
      yesLabel: 'Install anyway', noLabel: 'Stop', cautious: true,
      warning: true}
  },
  'confirm-full': {...confirmScreen, source: 'fetch',
    facts: {...confirmScreen.facts, tested: false, trial: true}},
  ownership: {...confirmScreen, ownershipOpen: true},
  'ownership-ticked': {...confirmScreen, ownershipOpen: true, ownershipTicked: true},
  'progress-copy': {...installRun, phases: phasesAt({done: 1, current: 1, status: 'running'}),
    live: {secondsInPhase: 22, event: {index: 1, number: 9, files: 34, bytes: 9400000, total: 17100000,
      file: '/tmp/sda1/freetvbox/freetvbox-games/pictures/racer/coast-road.kit'}}},
  'progress-restart': {...installRun, phases: phasesAt({done: 2, current: 2, status: 'running',
    detail: 'The TV goes black for a bit, then the picture comes back'}),
  live: {secondsInPhase: 34, quietSeconds: 34}},
  'progress-recorder': {...installRun, phases: phasesAt({done: 3, current: 3, status: 'running',
    detail: 'Downloading the recorder'}), live: {secondsInPhase: 135, quietSeconds: 41}},
  'progress-slow': {...installRun, isSlow: true, phases: phasesAt({done: 7, current: 7,
    status: 'running', detail: 'The TV goes black for a bit, then the picture comes back'}),
  live: {secondsInPhase: 170, quietSeconds: 170}},
  'progress-running': {...installRun, musicAudible: true,
    phases: phasesAt({done: 4, current: 4, status: 'running'}), live: channelsFound},
  'progress-muted': {...installRun, musicAudible: false,
    phases: phasesAt({done: 4, current: 4, status: 'running'}), live: {secondsInPhase: 60,
      event: {kind: 'signal-search', index: 4, checked: 12, total: 32, found: 3}}},
  'progress-steps': {...installRun, showSteps: true, musicAudible: true,
    phases: phasesAt({done: 4, current: 4, status: 'running'}), live: channelsFound},
  progress: {
    screen: 'progress', steps: installSteps, step: 4, version, failed: true, action: 'install',
    phases: phasesAt({done: 4, current: 4, status: 'failed',
      error: 'No TV signal on any frequency.',
      advice: 'Check that the aerial cable is in the RF IN socket on the back of the box. ' +
        'Then click Try again.'})
  },
  'progress-stopped-restart': {screen: 'progress', steps: installSteps, step: 4, version, failed: true,
    action: 'install', phases: phasesAt({done: 2, current: 2, status: 'failed',
      ...failureOf(new Error('The box did not come back within 6 minutes.'), notBackWords)})},
  'progress-stopped-import': {screen: 'progress', steps: installSteps, step: 4, version, failed: true,
    action: 'install', phases: phasesAt({done: 6, current: 6, status: 'failed',
      error: 'The box closed the connection.', advice: 'Click Try again.'})},
  'progress-stopped-check': {screen: 'progress', steps: installSteps, step: 4, version, failed: true,
    action: 'install', phases: phasesAt({done: 0, current: 0, status: 'failed',
      error: 'The backup file from last time can\'t be read: `freetvbox-backup-2026-12-14.json`.',
      advice: 'Put it back in `/Users/jo/Documents`, then click Try again.'})},
  'progress-stopped-trial': {screen: 'progress', steps: installSteps, step: 4, version, failed: true,
    action: 'install', trial: 'reverted', phases: phasesAt({done: 5, current: 5, status: 'failed',
      error: 'The trial on factory version 1.0.1790 failed: The test recording has no TV data.',
      advice: 'The box restarts in Service Mode with the Fetch software. The installer removed its ' +
        'own files; the Fetch files are untouched.'})},
  'ssh-stop-blocked': sshStopped({cause: 'blocked', tvWorked: true}),
  'ssh-stop-not-running': sshStopped({cause: 'not-running', tvWorked: false}),
  'ssh-removing': {...installRun, phases: phasesAt({done: 5, current: 5, status: 'running'}), sshStop: {stage: 'removing'}},
  'ssh-remove': {...sshStopped({cause: 'blocked', tvWorked: true}),
    prompt: {id: 10, ...removePrompt(REMOVE_QUESTION)}},
  'ssh-removed': {screen: 'ssh-removed', steps: installSteps, step: 4, version, action: 'install',
    removal: {message: REMOVED_MESSAGE, advice: removedAdvice({filesRemoved: true})}},
  'unfinished-install': {screen: 'unfinished-install', steps: installSteps, step: 3, version,
    box: {...installedBox, version, unfinished: {action: 'install', answers: {}}}},
  'unfinished-install-service-mode': {screen: 'unfinished-install', steps: installSteps, step: 3,
    version, box: {...serviceModeBox, unfinished: {action: 'install', answers: {}}}},
  'unfinished-install-without-tv': {screen: 'unfinished-install', steps: installSteps, step: 3,
    version, box: {...serviceModeBox, unfinished: {action: 'install', answers: {}, withoutTv: true}}},
  'find-unfinished-install': {screen: 'find-the-box', steps: installSteps, step: 2, version,
    boxes: [{...serviceModeBox, unfinished: {action: 'install', answers: {}}}, installedBox],
    chosen: serviceModeBox.host},
  'pairing-code': {
    screen: 'progress', steps: installedSteps, step: 3, version, running: true, action: 'update',
    phases: phasesAt({done: 0, current: 0, status: 'running'}),
    prompt: {id: 2, kind: 'text', code: true, title: 'Type the code from the TV',
      detail: 'It has six digits. Then press OK on the remote.', yesLabel: 'Pair with the box',
      noLabel: 'Cancel'}
  },
  'pairing-code-again': {
    screen: 'progress', steps: installedSteps, step: 3, version, running: true, action: 'update',
    phases: phasesAt({done: 0, current: 0, status: 'running'}),
    prompt: {id: 3, kind: 'text', code: true, title: 'That code isn’t right. Try again.',
      detail: 'It has six digits. Then press OK on the remote.', yesLabel: 'Pair with the box',
      noLabel: 'Cancel'}
  },
  done: {...doneScreen, result: {...doneScreen.result,
    autoPicks: [{label: 'Fetch favourite 8', picked: '3 SBS ONE HD'}]}},
  'done-first': doneScreen,
  'done-weak': {...doneScreen, result: {...doneScreen.result,
    weakNotice: 'SBS has a weak signal, so its 4 channels were skipped. After you fix the ' +
      'aerial, choose Settings › Channels › Add channels › Scan for ' +
        'channels on the TV.'}},
  'done-setup': {...doneScreen, result: {...doneScreen.result, remoteLearnt: false,
    across: acrossOf({sources: noSources, source: 'fresh'})}},
  'done-repair': {...doneScreen, steps: installedSteps, step: 4, action: 'repair', box: sameBox,
    result: {...doneScreen.result, across: null}},
  'done-repair-offline': {...doneScreen, steps: installedSteps, step: 4, action: 'repair', box: sameBox,
    result: {...doneScreen.result, across: null, packagesNotice: PACKAGES_NOT_UPDATED}},
  'done-update': {...doneScreen, steps: installedSteps, step: 4, action: 'update', box: installedBox,
    result: {...doneScreen.result, across: null}},
  'done-reinstall': {...doneScreen, result: {...doneScreen.result, across: reinstalled}},
  'done-reinstall-missing': {...doneScreen, result: {...doneScreen.result,
    across: acrossOf({sources: allSources, source: 'fetch',
      ticks: {'restore-recordings': false},
      done: {recordings: 32, series: 13, favourites: 17, settings: 1, parental: 1},
      plan: {series: [{name: 'Harbour Street', reason: 'no-channel'}],
        favourites: [{channel: null}, {channel: null}]}})}},
  installed: {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: installedBox, chosen: 'keep', boxFacts
  },
  'installed-silent': {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: {...installedBox, isSilent: true}, chosen: 'keep', boxFacts
  },
  'installed-reading': {
    screen: 'installed', steps: installedSteps, step: 2, version, checking: true,
    box: installedBox, chosen: 'bring-in', boxFacts
  },
  'installed-same': {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: sameBox, chosen: 'keep', boxFacts
  },
  'installed-needs-scan': {screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox,
    chosen: 'bring-in', boxFacts: {signedIn: true, needsScan: true, recordings: 0, kept: {recordings: 0}, sources: null},
    notice: {kind: 'plain', title: NO_CHANNELS_YET, text: SCAN_THEN_NEXT}},
  'installed-nothing-left': {
    screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox, chosen: 'keep',
    boxFacts: {...boxFacts, sources: {...noSources, isLater: true, isInstalled: true}, summary: null}
  },
  'installed-fetch-unread': {
    screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox, chosen: 'keep',
    boxFacts: {...boxFacts, sources: {...noSources, isLater: true, isInstalled: true, isFetchUnread: true},
      summary: null}
  },
  'installed-new-computer': {
    screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox, chosen: 'bring-in',
    boxFacts: {signedIn: false, recordings: null, sources: null, summary: null}
  },
  'installed-unread': {
    screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox, chosen: 'keep',
    boxFacts: {...boxFacts, sources: null, summary: null}
  },
  'installed-old-fetch': {screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox,
    chosen: 'clear-fetch', boxFacts: clearFacts},
  'bring-in-old-fetch': {...bringInScreen, source: 'fresh', boxFacts: clearFacts, sources: clearFacts.sources},
  'clear-fetch': clearScreen,
  'clear-fetch-typed': {...clearScreen, typed: 'delete',
    boxFacts: {...clearFacts, sources: {...clearFacts.sources, fetch: null}}},
  'clear-fetch-progress': {...clearProgress, running: true,
    phases: [{title: 'Check the box', status: 'done'},
      {title: 'Delete the old Fetch recordings', status: 'running'}],
    live: {secondsInPhase: 40, event: {kind: 'clear', index: 1, done: 212, total: 560, freed: '268 GB'}}},
  'clear-fetch-failed': {...clearProgress, failed: true,
    phases: [{title: 'Check the box', status: 'done'},
      {title: 'Delete the old Fetch recordings', status: 'failed', error: clearProblem('lost')[0],
        advice: guiAdvice(clearProblem('lost')[1])}]},
  'clear-fetch-done': {screen: 'clear-fetch-done', steps: installedSteps, step: 4, version,
    action: 'clear-fetch', box: sameBox, result: {recordings: 560, freed: '707 GB', free: '740 GB',
      stays: otherFetchLine(fetchFiles)}},
  'installed-another-version': {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: {...installedBox, version: '2.0.0-custom', action: 'update', isAnotherVersion: true},
    chosen: 'keep', boxFacts
  },
  'progress-another-version': {
    screen: 'progress', steps: installedSteps, step: 3, version, running: true, action: 'update',
    box: {...installedBox, version: '2.0.0-custom', action: 'update', isAnotherVersion: true},
    phases: phasesAt({done: 1, current: 1, status: 'running'})
  },
  'installed-newer': {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: {...installedBox, version: '1.1.0', action: 'newer'}, chosen: 'keep', boxFacts
  },
  'installed-newer-uninstall': {
    screen: 'installed', steps: installedSteps, step: 2, version,
    box: {...installedBox, version: '1.1.0', action: 'newer'}, chosen: 'uninstall', boxFacts
  },
  'installed-report': {
    screen: 'installed', steps: installedSteps, step: 2, version, box: sameBox, chosen: 'report', boxFacts
  },
  'report-reading': {...reportScreen, step: 3, report: {isReading: true}},
  'report-ready': reportScreen,
  'report-saved': {...reportScreen, report: {...reportScreen.report,
    saved: {name: 'freetvbox-report.txt', folder: 'Documents'}}},
  'report-not-saved': {...reportScreen, report: {...reportScreen.report, isNotSaved: true}},
  'report-short': {...reportScreen, report: {...reportScreen.report, isShort: true}},
  'report-open': {...reportScreen, isReportOpen: true},
  'report-no-reply': {...reportScreen, step: 3, report: {error: reportError(NO_REPLY)}},
  'report-other-computer': {...reportScreen, step: 3, report: {error: reportError(OTHER_COMPUTER)}},
  'bring-in': bringInScreen,
  'bring-in-last': {...bringInScreen, source: 'last-install'},
  'bring-in-fetch': {...bringInScreen, source: 'fetch'},
  'bring-in-rest': {...bringInScreen, source: 'last-install', sources: {...laterSources, fetch: null,
    lastInstall: {...lastInstall, recordings: 0, isRest: true}}},
  'bring-in-deleting': {...bringInScreen, checking: true},
  'progress-bring-in': {
    screen: 'progress', steps: installedSteps, step: 3, version, chosen: 'bring-in', box: sameBox, running: true, action: 'bring-in',
    phases: [{title: 'Check the box', status: 'done'},
      {title: 'Bring in your recordings and settings', status: 'running'},
      {title: 'Finish', status: 'waiting'}],
    live: {secondsInPhase: 12, event: {kind: 'import', index: 1, done: 6, total: 32}}
  },
  'bring-in-done': {
    screen: 'bring-in-done', steps: installedSteps, step: 4, version, action: 'bring-in',
    result: {across: acrossOf({sources: laterSources, source: 'fresh', channels: null,
      kept: {brought: true, settings: false, recordings: 12}, done: {recordings: 32}})}
  },
  'bring-in-failed': {
    screen: 'progress', steps: installedSteps, step: 3, version, chosen: 'bring-in', box: sameBox,
    action: 'bring-in', failed: true,
    phases: [{title: 'Check the box', status: 'done'},
      {title: 'Bring in your recordings and settings', status: 'failed',
        error: 'The box closed the connection.', advice: 'Click Try again.'},
      {title: 'Finish', status: 'waiting'}]
  },
  'uninstall-confirm': {
    screen: 'uninstall-confirm', steps: installedSteps, step: 2, version, box: installedBox,
    keep: true, boxFacts
  },
  'uninstall-confirm-paired': {
    screen: 'uninstall-confirm', steps: installedSteps, step: 2, version, box: installedBox,
    keep: true, boxFacts: {...boxFacts, canFinish: false, installedFrom: 'Lounge-iMac'}
  },
  'uninstall-running': uninstallProgress({done: 3, detail: 'Putting Fetch recordings back'}),
  'uninstall-failed': {...uninstallProgress({done: 0}), running: false, failed: true,
    phases: uninstallTitles.map((title, index) => index
      ? {title, status: 'waiting'}
      : {title, status: 'failed', error: 'No Freetvbox box answered at `192.168.1.52`.',
        advice: 'Check that the box is on, that the address is right, and that this computer is ' +
          'on the same network.'})},
  'uninstall-failed-delete': {...uninstallProgress({done: 1}), running: false, failed: true,
    lastRun: {action: 'uninstall', keep: false},
    phases: uninstallTitles.map((title, index) => ({title,
      status: ['done', 'failed'][index] ?? 'waiting', ...(index === 1 && {
        error: 'The new boot files do not parse on the box.', advice: 'Click Try again.'})}))},
  'find-freetvbox': {
    screen: 'find-the-box', steps: installedSteps, step: 1, version, flow: 'manage',
    searching: false, chosen: installedBox.host,
    boxes: [installedBox, {...installedBox, host: '192.168.1.57', network: 'Ethernet'}]
  },
  'find-locked': {
    screen: 'find-the-box', steps: installedSteps, step: 1, version, flow: 'manage',
    searching: false, chosen: '192.168.1.60',
    boxes: [{kind: 'locked', host: '192.168.1.60', network: 'Ethernet', mac: null, action: 'locked',
      installedFrom: null, isUninstallKnown: false}]
  },
  'find-locked-uninstall': {
    screen: 'find-the-box', steps: installedSteps, step: 1, version, flow: 'manage',
    searching: false, chosen: '192.168.1.60',
    boxes: [{kind: 'locked', host: '192.168.1.60', network: 'Ethernet', mac: null, action: 'locked',
      installedFrom: 'Lounge-iMac', isUninstallKnown: true}]
  },
  'find-none': {
    screen: 'find-the-box', steps: installedSteps, step: 1, version, flow: 'manage',
    searching: false, boxes: [], chosen: null, cleaned: true,
    notice: {kind: 'plain', title: 'No box with Freetvbox on this network.',
      text: 'Check that the box is on. If the TV shows “Uninstall stopped”, plug a network cable ' +
        'into the box, then click Search again. If the TV shows the Fetch software, Freetvbox is ' +
        'already gone.'}
  },
  unfinished: {
    screen: 'unfinished', steps: installedSteps, step: 2, version,
    box: {...installedBox, host: '192.168.1.60', network: 'Ethernet', kind: 'unfinished',
      uninstall: 'stopped', level: 'a', action: 'finish'}
  },
  'unfinished-reason': {
    screen: 'unfinished', steps: installedSteps, step: 2, version,
    box: {...installedBox, host: '192.168.1.60', network: 'Ethernet', kind: 'unfinished',
      uninstall: 'stopped', level: 'a', action: 'finish'},
    notice: {kind: 'error', title: 'The box stopped the uninstall.',
      text: 'Files couldn\'t be deleted from `/tmp/sda1/freetvbox/alpine`.'}
  },
  uninstalled: uninstalledScreen({level: 'a'}),
  'uninstalled-deleted': uninstalledScreen({level: 'b', settingsKept: false}),
  'uninstalled-windows': {...uninstalledScreen({level: 'a'}), platform: 'win32',
    folder: 'C:\\Users\\Bartholomew Featherstonehaugh-Cholmondeley\\.config\\freetvbox'},
  'uninstalled-files-stay': uninstalledScreen({level: 'b', settingsKept: false, filesStay: true}),
  'uninstalled-unseen': uninstalledScreen({level: 'b', settingsKept: false, filesStay: null}),
  'uninstalled-login-left': uninstalledScreen({level: 'a', loginDeleted: false}),
  'no-reply': {screen: 'no-reply', steps: installedSteps, step: 3, version, box: installedBox},
  'no-reply-paired': {screen: 'no-reply', steps: installedSteps, step: 3, version,
    box: installedBox, boxFacts: {...boxFacts, canFinish: false, installedFrom: 'Lounge-iMac'}},
  'no-reply-stopped': {screen: 'no-reply', steps: installedSteps, step: 3, version,
    box: installedBox, isWaitStopped: true},
  'no-reply-checking': {
    screen: 'no-reply', steps: installedSteps, step: 3, version, box: installedBox, checking: true
  }
}
