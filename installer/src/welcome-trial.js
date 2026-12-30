import {DATA_DIR} from './box.js'
import {copyFiles} from './fast-copy.js'
import {remoteCommand} from './failure-report.js'
import {askBoxWith, readPlayerAt, remotePart, tryVideo, videoProblem} from './trial-tv.js'
import {deleteTest} from './tvheadend.js'

export const TRIAL_VIDEO = 'freetvbox-install-check.ts'
const VIDEO_SECONDS = 60
const ON_BOX = `${DATA_DIR}/alpine/recordings/${TRIAL_VIDEO}`

export const playTrialVideo = async ({shell, client, ui, video, receiver, address, tvHold, trialRun,
  mustPlay = true, copy = copyFiles, play = tryVideo, now = Date.now}) => {
  let uuid = null
  try {
    await copy({shell, ui, receiver, files: [{data: video, path: ON_BOX, mode: '644'}]})
    uuid = await addAsRecording({client, bytes: video.length, now})
    await tvHold.release()
    const parts = await play({recording: uuid, askBox: askBoxWith(shell),
      readPlayer: readPlayerAt(address)})
    const remote = await shell.run(remoteCommand()).catch(() => ({output: ''}))
    trialRun.parts = [...parts, remotePart(remote.output)]
    const problem = videoProblem(parts)
    if (problem && mustPlay) throw new Error(problem)
    await tvHold.hold()
    tvHold.beatAt(address)
    return trialRun.parts
  } finally {
    if (uuid) await deleteTest({client, uuid}).catch(() => null)
    await shell.run(`rm -f ${ON_BOX}`).catch(() => null)
  }
}

const addAsRecording = async ({client, bytes, now}) => {
  const stop = Math.floor(now() / 1000) - VIDEO_SECONDS
  const start = stop - VIDEO_SECONDS
  const {uuid} = await client.call('dvr/entry/create', {conf: {enabled: true, start, stop,
    start_extra: 0, stop_extra: 0, channelname: 'Freetvbox', title: {eng: 'Freetvbox install check'},
    files: [{filename: `/recordings/${TRIAL_VIDEO}`, start, stop, size: bytes}]}})
  if (!uuid) throw new Error('TVHeadend did not add the test video.')
  return uuid
}
