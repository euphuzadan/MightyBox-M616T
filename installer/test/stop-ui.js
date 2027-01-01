import {EventEmitter} from 'node:events'

export const listeningUi = ({interactive = true} = {}) => {
  const lines = []
  const say = (text) => lines.push(text)
  return {lines, info: say, warn: say, title: say, line: say, table: say, interactive: () => interactive,
    step: async (label, action) => action()}
}

export const pretendProcess = () => {
  const events = new EventEmitter()
  const run = {code: null}
  return {run, on: events, once: (...given) => events.once(...given), off: (...given) => events.off(...given),
    exit: (code) => { run.code ??= code },
    stop: async (signal = 'SIGINT') => {
      events.emit(signal)
      await new Promise((resolve) => setTimeout(resolve, 20))
      return run.code
    }}
}
