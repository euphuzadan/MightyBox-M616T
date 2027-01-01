import {StepError} from '../../installer/src/ui.js'
import {OFFLINE_QUESTION} from '../../installer/src/alpine.js'
import {phaseOfLabel, stepLine} from '../../installer/src/phases.js'
import {NO_SIGNAL} from '../../installer/src/no-signal-words.js'
import {finishQuestion, PUT_BACK_QUESTION} from '../../installer/src/uninstall.js'
import {eraseQuestion} from '../../installer/src/drive-setup.js'
import {ERASE_ANYWAY_WORD, ERASE_WORD} from '../../installer/src/drive-words.js'
import {REMOVE_KEEPS_QUESTION, REMOVE_QUESTION, removePrompt} from '../../installer/src/ssh-words.js'
import {CODE_AGAIN_QUESTION, CODE_QUESTION} from '../../installer/src/computer-pairing.js'

const codePrompt = (title) => ({kind: 'code', title,
  detail: 'It has six digits. Then press OK on the remote.', yesLabel: 'Pair with the box',
  noLabel: 'Cancel'})

const finishPrompt = (recordings) => ({kind: 'confirm', title: 'Finish the uninstall?',
  detail: `The last uninstall on this box did not finish. ${recordings} Keep the network ` +
    'cable in.', yesLabel: 'Finish the uninstall', noLabel: 'Not now'})

const PROMPTS = {
  [REMOVE_QUESTION]: removePrompt(REMOVE_QUESTION),
  [REMOVE_KEEPS_QUESTION]: removePrompt(REMOVE_KEEPS_QUESTION),
  'Install Freetvbox on this box?': {preanswered: true},
  'Type "uninstall" to go on: ': {preanswered: null},
  'Uninstall?': {preanswered: true},
  [eraseQuestion(ERASE_WORD)]: {preanswered: null},
  [eraseQuestion(ERASE_ANYWAY_WORD)]: {preanswered: null},
  [CODE_QUESTION]: codePrompt('Type the code from the TV'),
  [CODE_AGAIN_QUESTION]: codePrompt('That code isn’t right. Try again.'),
  [finishQuestion('a')]: finishPrompt('It keeps your Freetvbox recordings.'),
  [finishQuestion('b')]: finishPrompt('It deletes your Freetvbox recordings for good.'),
  [finishQuestion('c')]: finishPrompt('It keeps your Freetvbox recordings and ends in ' +
    'Service Mode.'),
  [PUT_BACK_QUESTION]: {kind: 'confirm', title: 'Copy the Fetch start-up setting to the box?',
    detail: 'The box has no usable copy of it. This computer has one that matches.',
    yesLabel: 'Copy it', noLabel: 'Stop'},
  'Install with this USB stick in the box?': {kind: 'confirm',
    title: 'Take the PhoenixDVR USB stick out',
    detail: 'With this stick in the box, PhoenixDVR starts at the next restart, and the install ' +
      'can\'t finish. Choose Stop, take the stick out, then try again. If this is not a ' +
      'PhoenixDVR stick, choose Install anyway.', yesLabel: 'Install anyway', noLabel: 'Stop',
    cautious: true, warning: true},
  [OFFLINE_QUESTION]: {kind: 'confirm', title: 'Check the internet connection',
    detail: 'This computer can\'t reach the servers that the box downloads from. Choose Stop, ' +
      'check that the internet works, then try again. If the internet works for the box and only ' +
      'this computer is blocked, choose Install anyway.', yesLabel: 'Install anyway',
    noLabel: 'Stop', cautious: true, warning: true}
}

const BUTTONS = [
  [/^Delete what was kept on /, 'Delete', 'Cancel'],
  [/^Import (\d+) Fetch recordings\?$/, 'Import $1 recordings', 'Skip'],
  [/^Fix the channel and episode details of (\d+) /, 'Fix $1 recordings', 'Skip'],
  [/^Import (\d+) series recordings from Fetch\?$/, 'Import $1 series recordings', 'Skip'],
  [/^Replace your \d+ favourite channels /, 'Replace favourites', 'Keep mine',
    'The Fetch favourites take the place of the ones in Freetvbox.'],
  [/^Import (\d+) favourite channels from Fetch\?$/, 'Import $1 favourites', 'Skip',
    'Freetvbox gets the same favourites, in the same order.'],
  [/^Import these Fetch settings: /, 'Import settings', 'Skip'],
  [/^Import the Fetch parental lock\?$/, 'Import parental lock', 'Skip'],
  [/^Which channel is Fetch favourite /, 'Use this channel', null]
]

const QUESTION_REWRITES = [
  [new RegExp(String.raw`^Move (\d+) Fetch recordings into TVHeadend\? ` +
    String.raw`Files move on the same drive; nothing is copied\.$`),
    'Import $1 Fetch recordings? They move on the same hard drive, so nothing is copied.'],
  [new RegExp(String.raw`^Fix the channel and episode details of (\d+) imported recordings\? ` +
    String.raw`(\d+) get a new TVHeadend entry for the same file`),
    'Fix the channel and episode details of $1 recordings imported from Fetch? ' +
    '$2 get a new recording entry for the same file'],
  [/^Add (\d+) series recordings from Fetch \(same show, same channel\)\?$/,
    'Import $1 series recordings from Fetch? ' +
    'Each one records the same show on the same channel.'],
  [/^Turn on the parental lock with the Fetch PIN and the rating limit (.+)\?$/,
    'Import the Fetch parental lock? Freetvbox uses the Fetch PIN and the rating limit $1.'],
  [/^On Fetch, favourite (\d+) (.+)\. Which channel is it\?$/,
    'Which channel is Fetch favourite $1? On Fetch, favourite $1 $2.'],
  [/^Replace the (\d+) Freetvbox favourites with (\d+) from Fetch\?$/,
    'Replace your $1 favourite channels with the $2 from Fetch?'],
  [/^Save (\d+) favourite channels from Fetch\?$/, 'Import $1 favourite channels from Fetch?'],
  [/^Copy (.+) from Fetch \(used after the next restart\)\?$/,
    'Import these Fetch settings: $1? They take effect after the next restart.']
]

export const PROGRESS_MS = 200
export const SSH_STOP = 'ssh-stop'

export const createGuiUi = ({plan, emit, prompt, answers = null, now = Date.now, later = setTimeout,
  cancelLater = clearTimeout}) => {
  const log = []
  const shells = new Set()
  const autoPicks = []
  const unasked = []
  const skipped = new Set()
  const state = {phase: -1, detail: null, progress: null, progressAt: -Infinity, timer: null}
  const isAnswered = (key) => Boolean(answers && key)

  const answerFromConfirm = ({key, question}) => {
    if (!Object.hasOwn(answers, key)) return answerUnasked(question)
    const yes = answers[key] === true
    record(`  ${yes ? 'yes' : 'no'} (chosen on the page)`)
    return yes
  }

  const answerUnasked = (question) => {
    unasked.push(question)
    record('  no (not on the page)')
    return false
  }

  const record = (text) => log.push(`${new Date(now()).toISOString()} ${text}`)

  const moveTo = (wanted) => {
    const phase = wanted === null ? null : firstNotSkipped(wanted)
    if (phase === null || phase <= state.phase) return
    dropProgress()
    state.progressAt = -Infinity
    leavePhasesBefore(phase)
    state.phase = phase
    emit({type: 'phase', index: phase, status: 'running'})
  }

  const firstNotSkipped = (phase) => skipped.has(phase) ? firstNotSkipped(phase + 1) : phase

  const leavePhasesBefore = (phase) => {
    for (let index = Math.max(state.phase, 0); index < phase; index++) {
      emit({type: 'phase', index, status: skipped.has(index) ? 'skipped' : 'done'})
    }
  }

  const step = async (label, action) => {
    moveTo(phaseOfLabel({plan, label}))
    record(`… ${label}`)
    showStep(label)
    try {
      const result = await action()
      if (isShell(result)) shells.add(result)
      record(`✓ ${label}`)
      return result
    } catch (error) {
      record(`✗ ${label}: ${error?.message ?? error}`)
      throw error instanceof StepError ? error : new StepError({label, cause: error})
    }
  }

  const enter = (label) => {
    record(`… ${label}`)
    moveTo(phaseOfLabel({plan, label}))
  }

  const detail = (text) => {
    if (!text || text === state.detail) return
    state.detail = text
    record(text)
    emit({type: 'detail', index: state.phase, text})
  }

  const showStep = (label) => {
    const text = stepLine(label)
    if (!text) return
    dropProgress()
    emit({type: 'detail', index: state.phase, text})
  }

  const info = (text) => {
    record(text)
    const event = progressIn(text)
    if (event) progress(event)
  }

  const progress = ({text, ...event}) => {
    if (text) record(text)
    state.progress = {...event, type: 'progress', index: state.phase}
    if (state.timer) return
    const waitMs = state.progressAt + PROGRESS_MS - now()
    if (waitMs <= 0) return sendProgress()
    state.timer = later(sendProgress, waitMs)
  }

  const sendProgress = () => {
    const event = state.progress
    dropProgress()
    state.progressAt = now()
    if (event) emit(event)
  }

  const dropProgress = () => {
    cancelLater(state.timer)
    Object.assign(state, {timer: null, progress: null})
  }

  const confirm = async (question, key) => {
    const known = PROMPTS[question]
    record(`? ${question}`)
    if (known && 'preanswered' in known) return known.preanswered
    if (isAnswered(key)) return answerFromConfirm({key, question: questionText(question)})
    const answer = await prompt({kind: 'confirm', ...promptCopy(question)})
    record(`  ${answer ? 'yes' : 'no'}`)
    return Boolean(answer)
  }

  const ask = async (question, key) => {
    const known = PROMPTS[question]
    record(`? ${question}`)
    if (known && 'preanswered' in known) return known.preanswered
    if (isAnswered(key)) {
      const yes = answerFromConfirm({key, question: questionText(question)})
      return yes ? known?.yes ?? 'y' : known?.no ?? 'n'
    }
    if (known?.kind === 'confirm') {
      const yes = await prompt({kind: 'confirm', ...promptCopy(question)})
      return yes ? known.yes : known.no
    }
    const answer = await prompt({kind: 'text', ...promptCopy(question),
      code: known?.kind === 'code'})
    return answer === null || answer === undefined ? null : String(answer).trim()
  }

  const choose = async (question, options, chosen = 0, {key, label} = {}) => {
    record(`? ${question}`)
    if (isAnswered(key)) {
      autoPicks.push({label: label ?? question, picked: options[chosen]})
      record(`  ${options[chosen]} (picked without a question)`)
      return chosen
    }
    const picked = await prompt({kind: 'choose', ...promptCopy(question), options, chosen})
    return Number.isInteger(picked) && picked >= 0 && picked < options.length ? picked : chosen
  }

  const chooseAfterStop = async (page) => {
    record(`? ${page.title}`)
    return prompt({kind: SSH_STOP, page})
  }

  const chooseWithoutSignal = async (page) => {
    record(`? ${page.title}`)
    const answer = await prompt({kind: NO_SIGNAL, page})
    record(`  ${answer ?? 'no answer'}`)
    return answer
  }

  const finish = () => {
    dropProgress()
    leavePhasesBefore(plan.phases.length)
    state.phase = plan.phases.length
  }

  const fail = (failure) => {
    dropProgress()
    record(`Stopped: ${failure.message}`)
    if (failure.advice) record(`What to do: ${failure.advice}`)
    emit({type: 'phase', index: Math.max(state.phase, 0), status: 'failed', ...failure})
  }

  const closeShells = () => {
    for (const shell of shells) {
      try {
        shell.close?.()
      } catch {
        record('A connection to the box did not close.')
      }
    }
    shells.clear()
  }

  return {
    line: (text = '') => { if (text) record(text) },
    title: (text) => record(`# ${text}`),
    info,
    warn: (text) => record(`! ${text}`),
    table: (rows) => rows.forEach(([key, value]) => record(`  ${key}: ${value}`)),
    step,
    enter,
    detail,
    progress,
    ask,
    confirm,
    choose,
    chooseAfterStop,
    chooseWithoutSignal,
    skipPhase: (index) => skipped.add(index),
    pause: async () => {},
    interactive: () => true,
    fail,
    finish,
    closeShells,
    log: () => [...log],
    autoPicks: () => [...autoPicks],
    unasked: () => [...unasked],
    phase: () => state.phase
  }
}

export const guiQuestion = (question) => QUESTION_REWRITES.reduce(
  (text, [pattern, replacement]) => text.replace(pattern, replacement), String(question))

const questionText = (question) => {
  const known = PROMPTS[question]
  return known?.title ? `${known.title} ${known.detail}` : guiQuestion(question)
}

export const promptCopy = (question) => {
  const known = PROMPTS[question]
  if (known?.title) {
    const {title, detail, yesLabel = 'Yes', noLabel = 'No'} = known
    return {title, detail, yesLabel, noLabel, ...(known.cautious && {cautious: true}),
      ...(known.warning && {warning: true})}
  }
  const [, title, detail = ''] = /^(.+?\?)(?: (.+))?$/.exec(guiQuestion(question)) ??
    [null, guiQuestion(question)]
  const buttons = buttonLabels(title)
  return {title, detail: detail || buttons.fallbackDetail || '', yesLabel: buttons.yesLabel,
    noLabel: buttons.noLabel}
}

const buttonLabels = (title) => {
  for (const [pattern, yesTemplate, noLabel, fallbackDetail] of BUTTONS) {
    const found = pattern.exec(title)
    if (!found) continue
    const yesLabel = yesTemplate.replace(/\$(\d)/g, (_, index) => found[Number(index)])
    return {yesLabel, noLabel, fallbackDetail}
  }
  return {yesLabel: 'Yes', noLabel: 'No'}
}

const isShell = (value) => Boolean(value) && typeof value.run === 'function' &&
  typeof value.close === 'function'

const progressIn = (text) => {
  const [, done, total] = /^(\d+) of (\d+)$/.exec(text) ?? []
  return done ? {kind: 'import', done: Number(done), total: Number(total)} : null
}
