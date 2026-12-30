import fs from 'node:fs'

const TABLE = new URL('../freetvboxd/own_stream_reasons.h', import.meta.url)
const ROW = /^ {2}\{"(\w+)",\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\},$/gm

export const streamReasons = () => [...fs.readFileSync(TABLE, 'utf8').matchAll(ROW)]
  .map(([, refusal, text, brief, advice]) => ({refusal, text, brief, advice}))

export const reasonFields = (refusal, codec = '') => {
  const row = streamReasons().find((reason) => reason.refusal === refusal)
  const kind = codec ? ` (${codec.toUpperCase()})` : ''
  return {refusal, codec, reason: row ? `${row.text}${kind}. ${row.advice}`.trim() : '',
    reason_short: row?.brief ?? ''}
}
