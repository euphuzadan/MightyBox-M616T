import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api} from '../dom.js'
import {isScanning} from '../scan-words.js'

const POLL_MS = 5000

export const channelScanStore = reactive({scan: null})

export const followChannelScan = (onEnd) => {
  let isWatched = true
  let timer
  const look = async () => {
    const wasScanning = isScanning(channelScanStore.scan)
    const scan = await api('GET', 'channels/scan').catch(() => channelScanStore.scan)
    if (!isWatched) return
    channelScanStore.scan = scan
    if (wasScanning && !isScanning(scan)) await onEnd()
    if (isWatched) timer = setTimeout(look, POLL_MS)
  }
  look()
  return () => {
    isWatched = false
    clearTimeout(timer)
  }
}
