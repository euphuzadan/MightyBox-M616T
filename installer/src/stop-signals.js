const STOP_SIGNALS = {SIGHUP: 129, SIGINT: 130, SIGTERM: 143}

export const onStopSignal = ({tell, processEvents = process}) => {
  const stops = Object.entries(STOP_SIGNALS).map(([signal, code]) => [signal, async () => {
    try {
      await tell()
    } finally {
      processEvents.exit(code)
    }
  }])
  stops.forEach(([signal, stop]) => processEvents.once(signal, stop))
  return {close: () => stops.forEach(([signal, stop]) => processEvents.off(signal, stop))}
}
