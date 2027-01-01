export const VOLUME_KEYS = ['volup', 'voldown', 'mute']
export const ANSWER_AFTER_MS = 1200
export const ANSWER_TRIES = 3
export const BURST_GAP_MS = 4000

export const createVolumeAnswer = ({ask, tell, wait = setTimeout, now = Date.now}) => {
  let lastTapAt = -Infinity
  let newest = 0
  let triesLeft = 0
  let looking = false
  let told = false
  const lookLater = () => {
    looking = true
    wait(look, ANSWER_AFTER_MS)
  }
  const look = async () => {
    const tap = newest
    triesLeft -= 1
    const answer = told || triesLeft < 0 ? 'sent' : await ask().catch(() => 'sent')
    looking = false
    if (told) return
    if (answer === 'refused' || answer === 'unavailable') {
      told = true
      return tell()
    }
    if (tap !== newest || (answer === 'waiting' && triesLeft > 0)) lookLater()
  }
  const noteTap = () => {
    const tappedAt = now()
    if (tappedAt - lastTapAt >= BURST_GAP_MS) told = false
    lastTapAt = tappedAt
  }
  return async (key, post) => {
    if (!VOLUME_KEYS.includes(key)) return post()
    noteTap()
    const sent = await post()
    newest += 1
    triesLeft = sent ? ANSWER_TRIES : 0
    if (sent && !told && !looking) lookLater()
  }
}
