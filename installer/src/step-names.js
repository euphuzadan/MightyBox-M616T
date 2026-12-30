import {installPlan, phaseOfLabel} from './phases.js'
import {StepError} from './ui.js'

export const DETAILS_HINT = 'Run the command again with --details to see each step.'

export const withStepNames = ({ui, plan = installPlan, now = Date.now}) => {
  const state = {index: -1, isOpen: false, startedAt: 0}
  const skipped = new Set()
  const isQuiet = () => state.index > 0

  const close = (mark) => {
    if (!state.isOpen) return
    state.isOpen = false
    const seconds = Math.round((now() - state.startedAt) / 1000)
    if (skipped.has(state.index)) return ui.line(`- ${plan.phases[state.index]} (skipped)`)
    ui.line(`${mark} ${plan.phases[state.index]}${seconds > 2 ? ` (${durationWords(seconds)})` : ''}`)
  }

  const open = (index) => {
    close('✓')
    Object.assign(state, {index, isOpen: true, startedAt: now()})
    ui.line(`… ${plan.phases[index]}`)
  }

  const step = async (label, action) => {
    const index = phaseOfLabel({plan, label})
    if (index === null && !isQuiet()) return ui.step(label, action)
    if (index !== null && index > state.index) open(index)
    try {
      return await action()
    } catch (error) {
      close('✗')
      const cause = error instanceof StepError ? error.cause : error
      throw new StepError({label: plan.phases[state.index], cause, advice: error.advice})
    }
  }

  const say = (name) => (...words) => {
    if (isQuiet()) return
    if (name !== 'info') close('✓')
    ui[name](...words)
  }

  const asked = (name) => (...words) => {
    if (!isQuiet()) close('✓')
    return ui[name](...words)
  }

  return {...ui, step, title: say('title'), info: say('info'), table: say('table'),
    line: say('line'), ask: asked('ask'), confirm: asked('confirm'), choose: asked('choose'),
    skipPhase: (index) => skipped.add(index), finish: () => close('✓')}
}

const durationWords = (seconds) => {
  const minutes = Math.round(seconds / 60)
  return seconds < 90 ? `${seconds} s` : `${minutes} min`
}
