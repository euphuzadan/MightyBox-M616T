import {DATA_DIR} from './box.js'

const TIDY_SECONDS = 420
const NO_ANSWER = 0

export const tidyChannels = async ({shell, readings}) => {
  const frequencies = [...readings].filter(([, {locked}]) => locked)
    .map(([frequency, {strength, errors}]) =>
      ({frequency, strength: whole(strength), errors: whole(errors)}))
  const {code, output} = await shell.run(`/sbin/chroot ${DATA_DIR}/alpine /usr/bin/curl -s ` +
    `--max-time ${TIDY_SECONDS} -o /dev/null -w 'STATUS=%{http_code}' ` +
    `-H 'Content-Type: application/json' -d '${JSON.stringify({frequencies})}' ` +
    'http://127.0.0.1:9990/channels/tidy', {timeoutMs: (TIDY_SECONDS + 30) * 1000})
    .catch(() => ({code: 1, output: ''}))
  const status = code === 0 ? Number(/STATUS=(\d+)/.exec(output)?.[1]) || NO_ANSWER : NO_ANSWER
  const isDone = status === 200
  return {status, isDone, hasBlocked: !isDone && await hasBlockedChannels(shell)}
}

export const noTidy = async () => ({status: NO_ANSWER, isDone: false, hasBlocked: false})

const hasBlockedChannels = async (shell) => {
  const file = `${DATA_DIR}/parental`
  const {code, output} = await shell.run(`{ [ ! -e ${file} ] || { cat ${file} > /dev/null && ` +
    `! grep -q '^blocked=' ${file}; }; } && echo NONE_BLOCKED`).catch(() => ({code: 1, output: ''}))
  return code !== 0 || !output.includes('NONE_BLOCKED')
}

const whole = (value) => Math.round(Number(value)) || 0
