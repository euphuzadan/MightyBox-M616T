import os from 'node:os'
import path from 'node:path'
import {readBackupFile} from './backup-file.js'
import {withAdvice} from './ui.js'
import {fileSource} from './install-choices.js'
import {IN_THE_TERMINAL, TV_CHOICES, TV_CHOICE_TITLE, WITHOUT_TV, offersTvChoice, withoutTvNote}
  from './tv-choice.js'
import {FETCH_TITLE, FILE_CONTENTS, FILE_QUESTION, OTHERS_STAY, RECORDINGS_TITLE, SOURCE_TITLE,
  answersFor, answersOf, choicesOfLastTime, fetchSettingRows, firstSource, firstTicks, hasSourceChoice, isFetchAllUnread, nothingToBring, recordingRows,
  sameInstall, sourceNote, sourceRows} from './source-choice.js'

const LEFT_OUT_STAYS = 'Anything you leave out stays on the hard drive.'
const LAST_CHOICES = 'The last install didn’t finish. For TV channels, recordings and settings, press Enter to ' +
  'keep your choice from last time.'
const otherFileQuestion = ({name}) => `Press Enter to use ${name}, or type the path of another backup file: `
const FILE_PATH_QUESTION = 'Type the path of the backup file, or press Enter to go back: '

export const askSources = async ({ui, sources: found, backup: given = null, withoutTv = false,
  last = null, readFile = readBackupFile}) => {
  const backup = given ?? await backupOfLastTime({ui, last, readFile})
  const withFile = {...found, file: backup && fileSource(backup)}
  const {ticks, source: lastSource} = choicesOfLastTime({sources: withFile, unfinished: last})
  const state = {backup, sources: withFile, ticks: {...firstTicks(found), ...ticks}, lastSource}
  if (!given && !(withoutTv && offersTvChoice(found)) && isFirstAgain({state, last})) ui.info(LAST_CHOICES)
  const setFile = (backup) => {
    Object.assign(state, {backup, sources: {...state.sources, file: fileSource(backup)}})
    return 'file'
  }
  const finish = (source) => {
    const {backup, sources, ticks} = state
    showNote({ui, sources, source, ticks})
    return {answers: answersFor({sources, source, ticks}), sources,
      backup: source === 'file' ? backup : null}
  }
  if (offersTvChoice(found) && (withoutTv || await askWithoutTv({ui, isLast: last?.withoutTv}))) {
    const source = given ? 'file' : lastSource ?? firstSource(state.sources)
    withoutTvNote({sources: state.sources, source, bringIn: IN_THE_TERMINAL}).forEach((line) => ui.info(line))
    return {answers: answersFor({sources: state.sources, source, ticks: state.ticks}), sources: state.sources,
      backup: source === 'file' ? backup : null, withoutTv: true}
  }
  if (!hasSourceChoice(state.sources)) return askFirstInstall({ui, state, setFile, readFile, finish})
  if (recordingRows(state.sources).length) {
    ui.title(RECORDINGS_TITLE)
    ui.info(LEFT_OUT_STAYS)
    await askTicks({ui, ticks: state.ticks, rows: recordingRows(state.sources)})
  }
  const hasOneSource = sourceRows(state.sources).length === 1
  const source = given ? 'file' : hasOneSource ? firstSource(state.sources)
    : await askSource({ui, state, setFile, readFile})
  if (source === 'fetch') {
    await askTicks({ui, ticks: state.ticks, rows: fetchSettingRows(state.sources)})
  }
  return finish(source)
}

const isFirstAgain = ({state: {sources, lastSource}, last}) => {
  const answers = answersOf(last?.answers)
  if (!answers) return false
  if (!hasSourceChoice(sources)) return answers.source === firstSource(sources)
  return lastSource !== null && lastSource === sameInstall({sources, source: answers.source, installId: last.installId})
}

const askWithoutTv = async ({ui, isLast = false}) => {
  if (!ui.interactive()) return false
  ui.title(TV_CHOICE_TITLE)
  const picked = await ui.choose('Type a number:', TV_CHOICES.map(({title, detail}) => `${title}. ${detail}`),
    isLast ? TV_CHOICES.findIndex(({id}) => id === WITHOUT_TV) : 0)
  ui.info(`${TV_CHOICE_TITLE}: ${TV_CHOICES[picked].title}.`)
  return TV_CHOICES[picked].id === WITHOUT_TV
}

const askFirstInstall = async ({ui, state, setFile, readFile, finish}) => {
  const rows = [...recordingRows(state.sources), ...fetchSettingRows(state.sources)]
  if (rows.length) {
    ui.title(FETCH_TITLE)
    ui.info(LEFT_OUT_STAYS)
    await askTicks({ui, ticks: state.ticks, rows})
  } else if (!isFetchAllUnread(state.sources)) {
    ui.info(nothingToBring(state.sources))
  }
  const backup = ui.interactive() ? await askFirstFile({ui, readFile}) : null
  return finish(backup ? setFile(backup) : firstSource(state.sources))
}

const askFirstFile = async ({ui, readFile}) => {
  ui.info(FILE_CONTENTS)
  for (;;) {
    const typed = await ui.ask(`${FILE_QUESTION} Type its path, or press Enter to go on: `)
    if (!typed) return null
    const backup = await readTyped({ui, typed, readFile})
    if (backup) return backup
  }
}

const askSource = async ({ui, state, setFile, readFile}) => {
  ui.title(SOURCE_TITLE)
  ui.info(OTHERS_STAY)
  const rows = sourceRows(state.sources)
  const first = rows.findIndex(({id}) => id === (state.lastSource ?? firstSource(state.sources)))
  for (;;) {
    const {id, title} = rows[await ui.choose('Type a number:',
      rows.map((row) => `${row.title}. ${row.detail}`), first)]
    if (id !== 'file') {
      ui.info(`Settings: ${title}.`)
      return id
    }
    const typed = await ui.ask(state.backup ? otherFileQuestion(state.backup) : FILE_PATH_QUESTION)
    if (!typed && state.backup) return 'file'
    const backup = typed ? await readTyped({ui, typed, readFile}) : null
    if (backup) return setFile(backup)
  }
}

const askTicks = async ({ui, ticks, rows}) => {
  for (const {key, title, detail, ifForgotten} of rows) {
    if (detail) ui.info(`${title}: ${detail}${ifForgotten ? ` Answer n if ${ifForgotten}` : ''}`)
    ticks[key] = await ui.confirm(`${title}?`, key, {isYes: ticks[key] !== false})
  }
}

const readTyped = async ({ui, typed, readFile}) => {
  try {
    return await readFile(typedPath(typed))
  } catch (error) {
    ui.warn(fileProblem(error))
    return null
  }
}

export const readBackupOption = async ({file, readFile = readBackupFile, ...place}) => {
  try {
    return await readFile(fromHome({file, ...place}))
  } catch (error) {
    throw Object.assign(withAdvice(new Error(fileProblem(error)),
      `Nothing was changed. ${isFileError(error) ? 'Check the path after --backup.' : error.advice}`),
    {code: BACKUP_FILE_STOP})
  }
}

export const BACKUP_FILE_STOP = 'backup-file'

const isFileError = ({code}) => /^E[A-Z]+$/.test(code ?? '')

const backupOfLastTime = async ({ui, last, readFile}) => {
  if (!last?.backupFile) return null
  return readFile(last.backupFile).catch(() => {
    ui.warn(`The backup file from last time can’t be read: ${last.backupFile}`)
    return null
  })
}

const fileProblem = ({code, message}) => {
  if (!isFileError({code})) return message
  return ['ENOENT', 'ENOTDIR'].includes(code) ? 'There’s no file at that path.' : 'The file at that path can’t be read.'
}

export const typedPath = (typed, {home = os.homedir(), platform = process.platform} = {}) => {
  const quoted = /^(['"])(.*)\1$/.exec(typed.trim())
  const plain = quoted ? quoted[2]
    : platform === 'win32' ? typed.trim() : typed.trim().replace(/\\(.)/g, '$1')
  return fromHome({file: plain, home, platform})
}

const fromHome = ({file, home = os.homedir(), platform = process.platform}) =>
  file.startsWith('~/') || (platform === 'win32' && file.startsWith('~\\')) ? path.join(home, file.slice(2)) : file

const showNote = ({ui, sources, source, ticks}) => {
  if (!hasSourceChoice(sources)) return
  const {kind, lines} = sourceNote({sources, source, ticks})
  for (const line of lines) (kind === 'warning' ? ui.warn : ui.info)(line)
}
