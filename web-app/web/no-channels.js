import {isScanning, scanPercent, scanWords} from './scan-words.js'

const SCAN = 'open Live TV on the TV and press OK to scan for channels'
const WITHOUT_AERIAL = 'Games, your own videos and streams work without one.'
const TEXTS = {
  tv: {title: 'No TV channels',
    detail: `For TV, connect an aerial, then ${SCAN}. ${WITHOUT_AERIAL}`},
  radio: {title: 'No radio stations from the aerial',
    detail: `For these, connect an aerial, then ${SCAN}. ${WITHOUT_AERIAL}`},
}
const NONE_SHOWN = {tv: 'No TV channels found. Scan for channels on the TV.',
  radio: 'No radio stations found. Scan for channels on the TV.'}

export const hasNoAerialChannels = (guide) => Boolean(guide) && !guide.channels.length

export const emptyWords = ({guide, kind, scan = null}) => {
  if (!hasNoAerialChannels(guide)) return {title: NONE_SHOWN[kind], detail: ''}
  if (!isScanning(scan)) return TEXTS[kind]
  return {title: 'Scanning for channels', detail: scanWords(scan), percent: scanPercent(scan)}
}

export const streamChannels = ({guide, streams, kind}) => hasNoAerialChannels(guide)
  ? streams.filter(({radio}) => Boolean(radio) === (kind === 'radio'))
    .map(({id, number, name}) => ({uuid: id, number, name}))
  : []
