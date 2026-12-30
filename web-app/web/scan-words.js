const RUNNING_STAGES = ['checking_frequencies', 'scanning', 'adding_channels']
const CHECKED_PERCENT = 80
const READ_PERCENT = 95

export const isScanning = (scan) => RUNNING_STAGES.includes(scan?.stage)

export const scanWords = (scan) => {
  if (scan.stopping) return 'Stopping the scan'
  if (scan.stage === 'adding_channels') return 'Adding channels'
  if (scan.stage === 'scanning') return stepWords('Reading channels', scan.muxes_scanned, scan.muxes_total)
  return stepWords(scan.muxes_total ? 'Comparing signals' : 'Checking frequencies',
    scan.frequencies_checked, scan.frequencies_total)
}

export const scanPercent = (scan) => {
  if (scan.stage === 'adding_channels') return READ_PERCENT
  if (scan.stage === 'scanning') {
    return CHECKED_PERCENT + (READ_PERCENT - CHECKED_PERCENT) * share(scan.muxes_scanned, scan.muxes_total)
  }
  if (scan.muxes_total) return READ_PERCENT
  return CHECKED_PERCENT * share(scan.frequencies_checked, scan.frequencies_total)
}

const stepWords = (step, done, total) => (total ? `${step}: ${done} of ${total}` : step)

const share = (done, total) => (total ? Math.min(done / total, 1) : 0)
