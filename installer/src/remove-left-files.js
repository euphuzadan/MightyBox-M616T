import {endInFetch, prepareToRunHere, runSteps, sendRequest, uploadBootFiles} from './uninstall.js'
import {readUninstallState, UNINSTALL_PHASES} from './uninstall-state.js'
import {withAdvice} from './ui.js'

export const removeLeftFiles = async ({shell, ui = noSteps, payload, onStage}) => {
  await prepareToRunHere({shell})
  const state = await readUninstallState({shell})
  if (state.phase === UNINSTALL_PHASES.running) throw stillRemoving()
  const isAsked = state.phase !== UNINSTALL_PHASES.none
  await uploadBootFiles({shell, payload})
  if (isAsked) await endInFetch({shell})
  else await sendRequest({shell, level: KEEP_ALL, isRunHere: true})
  return runSteps({shell, ui, isRunHere: true, onStage,
    state: {...state, level: KEEP_ALL, phase: isAsked ? state.phase : UNINSTALL_PHASES.waiting}})
}

const KEEP_ALL = 'a'

const noSteps = {step: (_label, work) => work()}

const stillRemoving = () => withAdvice(
  new Error('The box is still removing the files of an earlier install.'),
  'Leave the box on. Wait 10 minutes, then try again.')
