import {install} from './install.js'
import {COPY, isBoxAway, stoppedInstallFacts} from './install-stopped.js'
import {installPlan, phaseOfLabel} from './phases.js'
import {onStopSignal} from './stop-signals.js'
import {chosenInstall} from './source-choice.js'
import {ERASE_STOPPED, SET_UP_STOPPED, stoppedLineOf} from './stopped-lines.js'
import {TRIAL_STOPS} from './trial-stops.js'
import {forgetUnfinishedInstall, noteUnfinishedInstall, unfinishedInstall} from './unfinished-install.js'

export const runInstallSteps = async ({ui, steps = ui, host, options, work = install, processEvents = process}) => {
  const run = {index: 0, label: null, hasNewDrive: false, isErased: false, agreed: null}
  const signals = onStopSignal({processEvents, tell: async () => {
    ui.warn('You stopped the install.')
    linesOfStop({ui, run}).forEach((line) => ui.info(line))
    await forgetUntouched(run)
  }})
  try {
    return await work({host, ui: watched({ui: steps, run}),
      options: {...options, onAgreed: async (agreed) => { run.agreed = await noteChoices(agreed) }}})
  } catch (error) {
    const trial = TRIAL_STOPS[codeOf(error)] ?? null
    const line = linesOfStop({ui, run, error, trial}).join(' ')
    await forgetUntouched(run, trial)
    throw line ? Object.assign(error, {stoppedLine: line}) : error
  } finally {
    signals.close()
  }
}

export const linesOfStop = ({ui, run, error = null, trial = null}) => {
  if (trial === 'removed') return []
  if (trial) return [stoppedInstallFacts({action: 'install', index: run.index, trial})]
  if (run.index < COPY) return [untouchedFacts({run, error}), run.agreed && goOnWords({ui, run})].filter(Boolean)
  return [stoppedInstallFacts({action: actionOf(run), index: run.index}), goOnWords({ui, run})]
}

const untouchedFacts = ({run, error}) => {
  if (run.hasNewDrive) return 'The hard drive is ready, but Freetvbox isn’t installed.'
  if (!error && DRIVE_STEPS.includes(run.label)) return run.isErased ? ERASE_STOPPED : SET_UP_STOPPED
  const isSaid = error && (stoppedLineOf(error) || /Nothing was (changed|deleted)/.test(`${error.message} ${error.advice}`))
  return isSaid ? stoppedLineOf(error) : stoppedInstallFacts({action: 'install', index: 0})
}

const goOnWords = ({ui, run}) => [
  'To carry on, run the same command again.',
  mayHaveNewAddress(run) && 'If the TV shows a new IP address, use that one.',
  run.agreed?.isSaved && keepsNote(run) && run.index < LAST_CHECK && ui.interactive() &&
    'The installer saved your choices and offers them again.',
].filter(Boolean).join(' ')

const mayHaveNewAddress = (run) => actionOf(run) === 'install' &&
  (isBoxAway({action: 'install', index: run.index}) || run.index === AFTER_RESTART)

const actionOf = ({agreed}) => agreed?.isUpdate ? 'update' : 'install'

const watched = ({ui, run}) => ({...ui, step: async (label, action) => {
  run.label = label
  run.index = Math.max(run.index, phaseOfLabel({plan: installPlan, label}) ?? 0)
  if (label === ERASE_STEP) run.isErased = true
  const result = await ui.step(label, action)
  if (label === LAST_DRIVE_STEP) run.hasNewDrive = true
  return result
}})

const noteChoices = async ({mac, chosen, isUpdate}) => {
  const earlier = await unfinishedInstall(mac)
  const ranFreetvbox = isUpdate && (earlier?.action !== 'install' || earlier.ranFreetvbox === true)
  const isSaved = Boolean(chosen?.answers) && await noteUnfinishedInstall({mac, action: 'install',
    answers: chosen.answers, withoutTv: chosen.withoutTv === true, backupFile: chosen.backup?.file ?? null, ranFreetvbox,
    settingsCame: false, installId: chosenInstall({sources: chosen.sources ?? {}, source: chosen.answers.source})?.id})
    .then(() => true, () => false)
  return {mac, isSaved, hadNote: Boolean(earlier), isUpdate: ranFreetvbox}
}

const forgetUntouched = async ({agreed, index}, trial = null) => {
  if (!agreed) return
  if (trial === 'removed' || !keepsNote({agreed, index})) await forgetUnfinishedInstall(agreed.mac)
}

const keepsNote = ({agreed, index}) => index >= COPY || agreed.hadNote

const codeOf = (error) => error.code ?? error.cause?.code

const AFTER_RESTART = 3
const LAST_CHECK = 7
const ERASE_STEP = 'Erase the hard drive'
const LAST_DRIVE_STEP = 'Write and read a test file on the hard drive'
const DRIVE_STEPS = [ERASE_STEP, 'Set up the hard drive', LAST_DRIVE_STEP]
