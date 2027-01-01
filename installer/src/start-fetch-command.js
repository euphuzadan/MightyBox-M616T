import {PART_WAY, showOlderBoxEnd, startFetch} from './failed-drive.js'
import {onStopSignal} from './stop-signals.js'
import {LEAVE_IT_ON} from './older-box-words.js'
import {stageTeller} from './uninstall.js'
import {forgetUnfinishedInstall} from './unfinished-install.js'

export const NOTHING_CHANGED = 'Nothing was changed on the box.'

export const runStartFetch = async ({ui, host, values = {}, start = startFetch, processEvents = process}) => {
  const run = {started: null}
  const signals = onStopSignal({processEvents, tell: () => ui.warn(stopWords(run))})
  try {
    const result = await start({host, ui, onStage: stageTeller(ui), onStart: (started) => { run.started = started },
      options: {dryRun: values['dry-run'], serviceMode: values['service-mode']}})
    if (startsFetch(result)) await forgetUnfinishedInstall(result.mac)
    showEnd({ui, result})
  } catch (error) {
    const isUnanswered = error.code === 'no-answer' && !run.started
    throw isUnanswered ? Object.assign(error, {stoppedLine: NOTHING_CHANGED}) : error
  } finally {
    signals.close()
  }
}

const startsFetch = ({dryRun, cancelled, serviceMode}) => !dryRun && !cancelled && !serviceMode

const stopWords = ({started}) => {
  if (!started) return NOTHING_CHANGED
  return started.isOlderBox ? LEAVE_IT_ON : PART_WAY
}

const showEnd = ({ui, result}) => {
  if (result.dryRun) return ui.info('Dry run: nothing was changed.')
  if (result.cancelled) return ui.info('Nothing was changed.')
  if (result.isOlderBox) return showOlderBoxEnd({ui})
  ui.info(result.serviceMode
    ? 'The box restarts in Service Mode.'
    : 'The box restarts with the Fetch software.')
  ui.info('If the TV shows nothing after 5 minutes, switch the box off at the wall and on again.')
}
