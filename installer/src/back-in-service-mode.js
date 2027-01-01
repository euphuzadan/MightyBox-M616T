import {boxNameIn} from './box-login.js'
import {arpTable, findBoxes, probeHost} from './discover.js'
import {neighboursIn, networkCards} from './reach-network.js'
import {nearCard, PROBE_MS} from './reach-steps.js'
import {sameMac} from './same-box.js'
import {withAdvice} from './ui.js'

export const BACK_IN_SERVICE_MODE = 'back-in-service-mode'
export const ON_THE_NETWORK = 'on-the-network'

export const whereIsBox = async ({mac, ...access}) => {
  const system = {...realSystem, ...access}
  if (await answersAsServiceMode({mac, system}).catch(() => false)) return BACK_IN_SERVICE_MODE
  return await isOnTheNetwork({mac, system}).catch(() => false) ? ON_THE_NETWORK : null
}

export const backInServiceMode = () => withAdvice(
  Object.assign(new Error('The box went back to Service Mode, so Freetvbox didn\'t start.'),
    {code: BACK_IN_SERVICE_MODE}),
  'Run "freetvbox find" to see it, then run install again. If it stops here again, run ' +
    '"freetvbox doctor <address>" and add its output to a bug report.')

export const NOT_ANSWERING = 'The box is on your network, but Freetvbox isn\'t answering.'

const realSystem = {find: findBoxes, probe: probeHost, readNeighbours: arpTable,
  cards: networkCards, macsNear: nearCard}

const answersAsServiceMode = async ({mac, system}) => {
  await system.find()
  const own = neighboursIn(await system.readNeighbours()).filter((entry) => sameMac(entry.mac, mac))
  const answers = await Promise.all(own.map(({host}) => system.probe({host, timeoutMs: PROBE_MS})))
  return answers.some((answer) => answer?.kind === 'service-mode' && !boxNameIn(answer.banner))
}

const isOnTheNetwork = async ({mac, system}) => {
  const seen = await Promise.all((await system.cards()).map((card) => system.macsNear(card)))
  return seen.flat().some((near) => sameMac(near, mac))
}
