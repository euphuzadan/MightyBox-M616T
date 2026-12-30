import {DATA_DIR} from './box.js'
import {SCAN_RECORD_FILE} from './channel-copies.js'
import {isRecorderId, recorderId} from './recorder-id.js'
import {muxFrequency} from './weak-channels.js'

const CURL = `/sbin/chroot ${DATA_DIR}/alpine /usr/bin/curl -s --max-time 4`
const ON_BOX = 'http://127.0.0.1:9990'
const GROUPS_COMMAND = `${CURL} ${ON_BOX}/signal/groups`
const CHECK_COMMAND = `${CURL} -X POST ${ON_BOX}/status/check`
const SCAN_COMMAND = `${CURL} ${ON_BOX}/channels/scan`
const TVHEADEND = 'http://127.0.0.1:9981'
const MUXES_COMMAND = `${CURL} '${TVHEADEND}/api/mpegts/mux/grid?limit=200'`
const SERVICES_COMMAND = `${CURL} '${TVHEADEND}/api/mpegts/service/grid?limit=2000'`
const ON_NOW_COMMAND = `${CURL} '${TVHEADEND}/api/epg/events/grid?mode=now&limit=1000'`
const LAST_SCAN_FILE = `${DATA_DIR}/channel-scan-last.json`
const LOG_COMMAND = 'for name in freetvboxd.older.log freetvboxd.previous.log freetvboxd.log; do ' +
  `grep -aE 'FREETVBOXD (CHANNEL SCAN|SIGNAL_CHECK) ' ${DATA_DIR}/$name 2>/dev/null; done | tail -120`
const GUIDE_LOG_COMMAND = "grep -aE 'epggrab|tbl-eit|TSID' " +
  `${DATA_DIR}/alpine/var/lib/tvheadend/tvheadend.log 2>/dev/null | ` +
  "grep -vE 'module .* created|scraper disabled' | tail -60"
const COMMAND_MS = 5000
const CHECK_MS = 16000
const REPORT_MS = 25000
const POLL_MS = 2000
const GUIDE_STREAMS = 2
const GUIDE_STREAM_BYTES = 376000

export const readSignalReport = async ({shell: box, pause = sleep, now = Date.now}) => {
  const shell = untilLate({shell: box, now, latest: now() + REPORT_MS})
  const signal = await freshSignal({shell, pause, now})
  const records = {boxScan: await readRecord({shell, file: LAST_SCAN_FILE}),
    installScan: await readRecord({shell, file: SCAN_RECORD_FILE})}
  const logs = async () => ({log: await linesFrom({shell, command: LOG_COMMAND}),
    guideLog: await linesFrom({shell, command: GUIDE_LOG_COMMAND})})
  if (!signal) return {frequencies: [], lastScan: null, ...records, ...await logs()}
  const muxes = await readEntries({shell, command: MUXES_COMMAND}) ?? []
  const services = await readEntries({shell, command: SERVICES_COMMAND})
  const onNow = await readEntries({shell, command: ON_NOW_COMMAND})
  const lastScan = await readJson({shell, command: SCAN_COMMAND})
  const every = {...records, ...await logs()}
  return {
    frequencies: await withGuideIds({shell, muxes, isTunerFree: signal.tuner_free,
      frequencies: frequencyFacts({groups: signal.groups ?? [], muxes, services, onNow})}),
    lastScan,
    ...every,
  }
}

export const frequencyFacts = ({groups, muxes, services = null, onNow = null}) => {
  const ofMux = muxes.filter(muxFrequency).map((mux) => ({
    frequency: muxFrequency(mux), onid: mux.onid, tsid: mux.tsid, scanned: mux.scan_result === 1,
    services: mux.num_svc, channels: mux.num_chn, enabled: Number(mux.enabled) > 0,
    epg: mux.epg, epg_module_id: mux.epg_module_id, eit_tsid_nocheck: mux.eit_tsid_nocheck,
    ...guideFacts({mux, services, onNow}),
  }))
  const frequencies = new Set([...ofMux, ...groups].map(({frequency}) => frequency))
  return [...frequencies].sort((a, b) => a - b).map((frequency) => ({
    ...ofMux.find((mux) => mux.frequency === frequency),
    ...signalFacts(groups.find((group) => group.frequency === frequency)),
    frequency,
  }))
}

const guideFacts = ({mux, services, onNow}) => {
  if (!services || !onNow) return {}
  const listed = new Set(onNow.map(({channelUuid}) => channelUuid))
  const ofMux = services.filter((service) =>
    service.multiplex_uuid === mux.uuid && service.channel?.length)
  const without = ofMux.filter(({channel}) => !channel.some((uuid) => listed.has(uuid)))
  return {channelsWithGuide: ofMux.length - without.length,
    channelsWithoutGuide: without.map(({svcname}) => svcname)}
}

const withGuideIds = async ({shell, muxes, isTunerFree, frequencies}) => {
  const isBare = ({channelsWithGuide, channelsWithoutGuide}) =>
    channelsWithGuide === 0 && channelsWithoutGuide.length > 0
  const bare = isTunerFree ? frequencies.filter(isBare).slice(0, GUIDE_STREAMS) : []
  for (const facts of bare) {
    const {uuid} = muxes.find((mux) => muxFrequency(mux) === facts.frequency)
    if (!isRecorderId(uuid)) continue
    facts.idsInGuideData = guideIdsIn(await outputOf({shell, command: guideIdsCommand(uuid)}))
  }
  return frequencies
}

const guideIdsCommand = (uuid) => `/sbin/chroot ${DATA_DIR}/alpine /bin/sh -c ` +
  `"curl -s --max-time 3 '${TVHEADEND}/stream/mux/${recorderId(uuid)}?pids=18&weight=1' | ` +
  `head -c ${GUIDE_STREAM_BYTES} | od -An -v -tx1 -w188 | cut -c1-51 | ` +
  "grep -E '^ 47 [4-7]0 12 1. 00 (4e|5.) ' | cut -c16-18,40-51 | sort | uniq -c\""

const guideIdsIn = (output) => output.split('\n')
  .map((line) => /^\s*(\d+)\s+(\w\w) (\w\w) (\w\w) (\w\w) (\w\w)$/.exec(line.trimEnd()))
  .filter(Boolean)
  .map(([, sections, table, ...ids]) => ({table: parseInt(table, 16), sections: Number(sections),
    onid: parseInt(ids[2] + ids[3], 16), tsid: parseInt(ids[0] + ids[1], 16)}))

const untilLate = ({shell, now, latest}) => ({
  run: async (command, options) => now() < latest ? shell.run(command, options) : {},
})

const signalFacts = (group) => group && {names: group.names, checked: group.checked,
  locked: group.locked, strength: group.strength, errorsLastHour: group.errors}

const freshSignal = async ({shell, pause, now}) => {
  const deadline = now() + CHECK_MS
  let signal = await readJson({shell, command: GROUPS_COMMAND})
  if (!signal?.tuner_free) return signal
  await outputOf({shell, command: CHECK_COMMAND})
  do {
    await pause(POLL_MS)
    signal = await readJson({shell, command: GROUPS_COMMAND}) ?? signal
  } while (signal.checking && now() < deadline)
  return signal
}

const readRecord = ({shell, file}) => readJson({shell, command: `cat ${file} 2>/dev/null`})

const readEntries = async (access) => (await readJson(access))?.entries ?? null

const linesFrom = async (access) => (await outputOf(access)).split('\n').filter(Boolean)

const readJson = async ({shell, command}) => {
  try {
    return JSON.parse(await outputOf({shell, command}))
  } catch {
    return null
  }
}

const outputOf = async ({shell, command}) => {
  const {output} = await shell.run(command, {timeoutMs: COMMAND_MS}).catch(() => ({}))
  return output || ''
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
