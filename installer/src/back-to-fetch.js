import * as box from './box.js'
import {FETCH_RUNLEVEL, STOPPED_PART_WAY, hasUnusedSetting, returnPlan, settingsChanged} from './fetch-return.js'
import {connectToBox} from './install.js'
import {FILES_STAY} from './older-box-words.js'
import {loadPayload} from './payload.js'
import {requireNoStick} from './phoenix-dvr.js'
import {removeLeftFiles} from './remove-left-files.js'
import {anotherBox, sameMac} from './same-box.js'
import {withAdvice} from './ui.js'

export const NOT_CONFIRMED = 'The installer couldn\'t confirm that the box will start the Fetch software.'

export const goBackToFetch = async ({host, mac, ui, connect = connectToBox,
  readPayload = loadPayload, onStage}) => {
  const shell = await connect({host, ui})
  try {
    return await restartIntoFetch({shell, mac, ui, readPayload, onStage})
  } finally {
    shell.close?.()
  }
}

export const restartIntoFetch = async ({shell, mac, ui, readPayload = loadPayload,
  onStage = () => {}}) => {
  const found = await box.describeBox(shell)
  if (!sameMac(found.mac, mac)) throw anotherBox()
  const {problem, work} = await readyToReturn({shell, found})
  if (problem) throw problem
  await requireNoStick({shell})
  if (work === 'script') {
    const payload = await readPayload().catch((error) => { throw damagedInstaller(error) })
    onStage('Removing the files of the earlier install')
    const {filesStay} = await removeLeftFiles({shell, ui, payload, onStage})
    if (filesStay) ui?.warn?.(FILES_STAY)
    return {isRestarting: true, ...(filesStay && {filesStay})}
  }
  await startFetchNext({shell}).catch((error) => { throw notConfirmed(error) })
  if (work === 'folder') await shell.run(`rm -rf ${box.INSTALL_DIR}; sync`).catch(() => {})
  await shell.run('sync; setsid sh -c "sleep 2; reboot" < /dev/null > /dev/null 2>&1 &')
    .catch(() => {})
  return {isRestarting: true}
}

export const readyToReturn = async ({shell, found}) => {
  const {copies} = await box.readEnvironment(shell)
  if (hasUnusedSetting({cmdline: found.cmdline, copies})) await shell.run(box.mountDriveCommand())
  const {problem, work} = await returnPlan({shell, found})
  return {problem, work, hasFiles: ['script', 'folder'].includes(work)}
}

const damagedInstaller = (error) => error.advice ? error
  : withAdvice(error, 'Nothing was changed. Download the installer again and run it.')

export const notConfirmed = ({message, advice = STOPPED_PART_WAY, code}) => withAdvice(
  Object.assign(new Error(NOT_CONFIRMED), {code, boxDetails: [`Back to Fetch: ${message}`]}), advice)

const startFetchNext = async ({shell}) => {
  const {copies: before} = await box.readEnvironment(shell)
  if (before.every(({RUNLEVEL}) => RUNLEVEL === FETCH_RUNLEVEL)) return
  const failure = await box.writeEnvironmentValue({shell, name: 'RUNLEVEL', value: FETCH_RUNLEVEL})
    .then(() => null, (error) => error)
  const {copies: after} = await box.readEnvironment(shell).catch((error) => { throw failure ?? error })
  if (!box.sameApartFrom({copies: [...before, ...after], names: ['RUNLEVEL']})) throw settingsChanged()
  if (failure) throw failure
}
