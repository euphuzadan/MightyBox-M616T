import {NO_SIGNAL, NO_SIGNAL_ANSWERS} from './no-signal-words.js'
import {withAdvice} from './ui.js'

export const searchUntilAnswered = async ({ui, search, prepare, resume, page, withoutTv = false,
  hasChannels = async () => false}) => {
  if (withoutTv && !await hasChannels()) {
    await prepare({isSkipped: true})
    return null
  }
  for (;;) {
    const found = await search().catch((error) => {
      if (!isNoSignal(error)) throw error
      return null
    })
    if (found) return found
    const facts = await prepare()
    if (withoutTv) return null
    const answer = await ui.chooseWithoutSignal?.(page(facts)) ?? NO_SIGNAL_ANSWERS.stop
    if (answer !== NO_SIGNAL_ANSWERS.again && answer !== NO_SIGNAL_ANSWERS.continue) throw noSignal()
    await resume()
    if (answer === NO_SIGNAL_ANSWERS.continue) return null
  }
}

export const noSignal = () => withAdvice(Object.assign(new Error('No TV signal on any frequency.'),
  {code: NO_SIGNAL}), 'Check the aerial cable is plugged into the box\'s RF IN socket, then run ' +
  'install again. To install without TV, add --without-tv.')

export const isNoSignal = (error) => [error, error?.cause].some((each) => each?.code === NO_SIGNAL)
