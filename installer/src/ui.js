import readline from 'node:readline/promises'
import {pageText} from './ssh-words.js'
import {NO_SIGNAL_ANSWERS, signalPageText} from './no-signal-words.js'

export const createUi = ({quiet = false, assumeYes = false} = {}) => {
  const colour = process.stdout.isTTY && !process.env.NO_COLOR
  const paint = (code, text) => colour ? `\x1b[${code}m${text}\x1b[0m` : text
  const live = createLiveLine({isTerminal: Boolean(process.stdout.isTTY)})
  const line = (text = '') => {
    live.clear()
    if (!quiet || text) process.stdout.write(`${text}\n`)
  }
  const step = async (label, action) => {
    const started = Date.now()
    line(`${paint('2', '…')} ${label}`)
    try {
      const result = await action()
      const seconds = ((Date.now() - started) / 1000).toFixed(0)
      line(`${paint('32', '✓')} ${label}${seconds > 2 ? paint('2', ` (${seconds} s)`) : ''}`)
      return result
    } catch (error) {
      line(`${paint('31', '✗')} ${label}`)
      throw error instanceof StepError ? error : new StepError({label, cause: error})
    }
  }
  const interactive = () => !assumeYes && Boolean(process.stdin.isTTY)
  const canAnswer = () => assumeYes || interactive()
  const ask = async (question) => {
    if (!interactive()) return null
    return (await askTerminal(question)).trim()
  }
  const confirm = async (question, _key, {isYes = false} = {}) => {
    if (assumeYes) return true
    const answer = await ask(`${question} ${isYes ? '[Y/n]' : '[y/N]'} `)
    return isYes && !answer ? true : /^y(es)?$/i.test(answer || '')
  }
  const pause = async (text) => {
    if (!interactive()) return
    await ask(`${paint('1', text)} `)
  }
  const choose = async (question, options, chosen = 0, {isSettled = false, label} = {}) => {
    if (isSettled) line(`  ${label}: ${options[chosen]}`)
    if (isSettled || !interactive()) return chosen
    for (const [index, option] of options.entries()) line(`    ${index + 1}. ${option}`)
    const answer = await askTerminal(`${question} [${chosen + 1}] `)
    const picked = Number(answer.trim()) - 1
    return Number.isInteger(picked) && picked >= 0 && picked < options.length ? picked : chosen
  }
  const chooseAfterStop = async (page) => {
    pageText(page).forEach((text) => line(`  ${text}`))
    if (!interactive()) return null
    const options = AFTER_STOP.map(({label}) => label)
    const picked = await choose('What do you want to do?', options, options.length - 1)
      .catch(() => options.length - 1)
    return AFTER_STOP[picked].answer
  }
  const chooseWithoutSignal = async (page) => {
    signalPageText(page).forEach((text) => line(`  ${text}`))
    if (!interactive()) return null
    const options = ['Try again', page.continueLabel, page.backLabel].filter(Boolean)
    const picked = await choose('What do you want to do?', options, 0).catch(() => null)
    return WITHOUT_SIGNAL[picked] ?? null
  }
  return {
    line,
    step,
    ask,
    confirm,
    pause,
    interactive,
    canAnswer,
    choose,
    chooseAfterStop,
    chooseWithoutSignal,
    progress: live.show,
    title: (text) => line(`\n${paint('1;36', text)}`),
    info: (text) => line(`  ${text}`),
    warn: (text) => line(`${paint('33', '!')} ${text}`),
    fail: (error) => {
      line(`\n${paint('31', 'Stopped:')} ${error.message}`)
      if (error.advice) line(`${paint('1', 'What to do:')} ${error.advice}`)
      if (error.cause && process.env.DEBUG) line(String(error.cause.stack || error.cause))
    },
    table: (rows) => {
      const width = Math.max(...rows.map(([key]) => key.length))
      for (const [key, value] of rows) line(`  ${key.padEnd(width)}  ${value}`)
    },
  }
}

const WITHOUT_SIGNAL = [NO_SIGNAL_ANSWERS.again, NO_SIGNAL_ANSWERS.continue, NO_SIGNAL_ANSWERS.stop]

const AFTER_STOP = [{label: 'Try again', answer: 'again'},
  {label: 'Remove Freetvbox', answer: 'remove'},
  {label: 'Stop here and leave Freetvbox on the box', answer: 'leave'}]

export const cutMiddle = ({text, width}) => {
  if (text.length <= width) return text
  const kept = Math.max(width - 1, 2)
  const end = Math.ceil(kept * 0.6)
  return `${text.slice(0, kept - end)}…${text.slice(-end)}`
}

export const createLiveLine = ({isTerminal, out = process.stdout}) => {
  let shown = false
  let quarter = 0
  const clear = () => {
    if (shown) out.write('\r\x1b[2K')
    shown = false
  }
  const show = ({kind, text, ...event}) => kind === 'copy' ? showCopy(event) : showText(text)
  const showText = (text) => {
    if (!isTerminal) return out.write(`  ${text}\n`)
    clear()
    out.write(`  ${text}`.slice(0, (out.columns || 80) - 1))
    shown = true
  }
  const showCopy = ({file, number, files, bytes, total}) => {
    const share = total ? bytes / total : 1
    const counts = `  ${Math.floor(share * 100)}% (${megabytes(bytes)} of ${megabytes(total)} MB), ` +
      `file ${number} of ${files}`
    if (isTerminal) {
      const width = (out.columns || 80) - counts.length - 3
      const name = width >= 12 ? `: ${cutMiddle({text: file, width})}` : ''
      clear()
      out.write(`${counts}${name}`)
      shown = true
      return
    }
    const reached = Math.floor(share * 4)
    if (reached < quarter) quarter = 0
    if (reached <= quarter) return
    quarter = reached === 4 ? 0 : reached
    out.write(`${counts}\n`)
  }
  return {show, clear}
}

const megabytes = (bytes) => (bytes / 1e6).toFixed(1)

export class StepError extends Error {
  constructor({label, cause, advice}) {
    super(`${label}: ${cause?.message || cause}`)
    this.name = 'StepError'
    this.label = label
    this.cause = cause
    this.advice = advice || cause?.advice
  }
}

const askTerminal = (question) => new Promise((resolve, reject) => {
  const prompt = readline.createInterface({input: process.stdin, output: process.stdout})
  const stopWithoutAnswer = () => {
    process.stdout.write('\n')
    reject(Object.assign(new Error('No answer was typed.'), {code: 'no-answer'}))
  }
  prompt.once('close', stopWithoutAnswer)
  prompt.question(question).then((answer) => {
    prompt.removeListener('close', stopWithoutAnswer)
    prompt.close()
    resolve(answer)
  }, reject)
})

export const withAdvice = (error, advice) => Object.assign(error, {advice})
