import {isAnotherVersion, newestRelease} from './another-version.js'
import {pairComputer} from './computer-pairing.js'
import {connectToBox} from './install.js'
import {installerComputerWords, readInstallerComputer} from './computer-name.js'
import {rememberLogins} from './made-files.js'
import {FILES_STAY} from './older-box-words.js'
import {loadPayload} from './payload.js'
import {boxDirectory} from './state.js'
import {onStopSignal} from './stop-signals.js'
import {uninstallStopped} from './stopped-lines.js'
import {withAdvice} from './ui.js'
import {forgetUnfinishedInstall} from './unfinished-install.js'
import {uninstall, requireAnswers, LOOK_AT_THE_TV} from './uninstall.js'
import {chooseUninstallTarget, uninstallTargetAt, isNewerVersion} from './uninstall-target.js'

export const runUninstall = async ({ui, address, values = {}, choose = chooseUninstallTarget,
  lookAt = uninstallTargetAt, readPayload = loadPayload, remove = uninstall,
  connect = connectToBox, readNewest = newestRelease, pair = pairComputer, logins = rememberLogins(), forgetInstall = forgetUnfinishedInstall, env = process.env,
  processEvents = process}) => {
  const run = {pairedMac: null, started: false, installedFrom: null, level: null}
  const deleteNewLogin = () => { if (run.pairedMac) logins.deleteNew(run.pairedMac) }
  const signals = onStopSignal({processEvents, tell: () => {
    deleteNewLogin()
    if (run.started) ui.warn(LOOK_AT_THE_TV)
  }})
  try {
    const options = optionsOf({values, address})
    requireAnswers({ui, options})
    if (!address) requireAddressWithoutQuestions({ui, options})
    const payload = await readPayload()
    const target = address ? await lookAt({host: address}) : await choose({ui})
    await requireCurrentCommand({target, version: payload.manifest?.version, env, readNewest})
    const result = await remove({host: target.host, ui, options,
      readPayload: async () => payload, onStart: () => { run.started = true },
      onLevel: (level) => { run.level = level },
      connect: async (access) => {
        const shell = await connect({...access, pair: (pairing) => {
          run.pairedMac = pairing.mac
          return pair(pairing)
        }})
        run.installedFrom = await readInstallerComputer({shell}).catch(() => null)
        return shell
      }})
    if (isUninstalling(result)) await forgetInstall(result.mac)
    showResult({ui, result, installedFrom: run.installedFrom, isNewLogin: run.pairedMac !== null && logins.isNew(run.pairedMac)})
  } catch (error) {
    throw run.level ? Object.assign(error, {stoppedLine: uninstallStopped(run.level)}) : error
  } finally {
    deleteNewLogin()
    signals.close()
  }
}

const requireAddressWithoutQuestions = ({ui, options}) => {
  if (ui.interactive() || options.dryRun || options.cancel) return
  throw withAdvice(new Error('With no questions, the uninstall needs the box address. Nothing ' +
    'was changed.'), 'Add the box address, such as 192.168.1.40. "freetvbox find" lists the boxes.')
}

const isUninstalling = ({dryRun, cancelled, cancelledRequest}) => !dryRun && !cancelled && !cancelledRequest

const optionsOf = ({values, address}) => ({dryRun: values['dry-run'],
  keepRecordings: values['keep-recordings'], serviceMode: values['service-mode'],
  deleteRecordings: values['delete-recordings'], finish: values.finish,
  askToFinish: values.finish && !address, cancel: values.cancel})

const requireCurrentCommand = async ({target, version, env, readNewest}) => {
  if (!isNewerVersion(target.version, version)) return
  if (isAnotherVersion({version: target.version, newest: await readNewest()})) return
  throw withAdvice(new Error(`The box has Freetvbox ${target.version}, which is newer than this ` +
    `command (${version}). Nothing was changed.`), env.FREETVBOX_RUN_ONCE
    ? 'Check the recovery notes for this MightyBox build before using the newest uninstall command.'
    : 'Run "freetvbox update", then try again.')
}

const showResult = ({ui, result, isNewLogin, installedFrom}) => {
  if (result.dryRun) return ui.info('Dry run: nothing was changed.')
  if (result.cancelled) {
    return ui.info(isNewLogin
      ? 'Nothing was deleted. The box still lists this computer as a paired computer.'
      : 'Nothing was changed.')
  }
  if (result.cancelledRequest) {
    return ui.info('The uninstall request was cancelled. Freetvbox stays installed.')
  }
  ui.title(result.finished ? 'The uninstall is finished' : 'The uninstall has started')
  ui.info(whatTheBoxDoes(result))
  if (result.filesStay) ui.warn(FILES_STAY)
  if (!result.finished) {
    ui.info('If the TV shows "Uninstall stopped", plug a network cable into the box and run ' +
      `this command ${isNewLogin ? `on ${installerComputerWords(installedFrom)}` : 'again'}.`)
  }
  if (result.keptCopy) ui.info(`A copy of the kept settings is on this computer: ${result.keptCopy}`)
  if (['a', 'c'].includes(result.level)) {
    ui.info('To get the kept recordings and settings back, install Freetvbox again.')
  }
  if (!isNewLogin && result.mac) showLoginLeft({ui, result})
}

const whatTheBoxDoes = ({finished, level}) => {
  const end = level === 'c' ? 'restarts in Service Mode' : 'starts the Fetch software'
  return finished
    ? `The box ${end}.`
    : `The box restarts, removes Freetvbox, then ${end}. This takes about 5 minutes. ` +
      'Don\'t unplug it.'
}

const showLoginLeft = ({ui, result}) => {
  const folder = boxDirectory(result.mac)
  ui.info(`The saved password for the box stays on this computer, in ${folder}. A stopped uninstall ` +
    'needs it.')
  ui.info(result.keptCopy
    ? 'Keep that folder if you might install Freetvbox again: it also has your settings.'
    : 'You can delete that folder when the TV shows ' +
      `${result.level === 'c' ? 'the Service Mode screen' : 'the Fetch software'}.`)
}
