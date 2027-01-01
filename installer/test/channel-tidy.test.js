import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {test} from 'node:test'
import {DATA_DIR} from '../src/box.js'
import {setUpTvheadend} from '../src/install.js'
import {tidyChannels} from '../src/channel-tidy.js'
import {assertChannelsComplete} from '../src/tvheadend.js'

const readings = new Map([[177500000, {locked: true, strength: 88.4, errors: 0}],
  [184500000, {locked: false}], [557500000, {locked: true, strength: 42}]])

const shellWith = (reply) => {
  const commands = []
  return {commands, run: async (command) => {
    commands.push(command)
    if (reply instanceof Error) throw reply
    return reply
  }}
}

test('the box gets the readings of the search, and only 200 counts', async () => {
  const shell = shellWith({code: 0, output: 'STATUS=200'})
  assert.deepEqual(await tidyChannels({shell, readings}), {status: 200, isDone: true, hasBlocked: false})
  const body = JSON.parse(/-d '([^']+)'/.exec(shell.commands[0])[1])
  assert.deepEqual(body, {frequencies: [{frequency: 177500000, strength: 88, errors: 0},
    {frequency: 557500000, strength: 42, errors: 0}]})
  for (const status of [403, 404, 409, 500]) {
    assert.deepEqual(await tidyChannels({shell: shellWith({code: 0, output: `STATUS=${status}`}),
      readings}), {status, isDone: false, hasBlocked: true})
  }
  for (const reply of [{code: 28, output: 'STATUS=000'}, {code: 0, output: ''}, new Error('closed')]) {
    assert.deepEqual(await tidyChannels({shell: shellWith(reply), readings}), {status: 0, isDone: false, hasBlocked: true})
  }
  const free = shellWith({code: 0, output: 'STATUS=409 NONE_BLOCKED'})
  assert.deepEqual(await tidyChannels({shell: free, readings}), {status: 409, isDone: false, hasBlocked: false})
})

test('the question about blocked channels is right for each file', async () => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'parental-'))
  const file = path.join(folder, 'parental')
  const answer = async () => {
    const shell = {run: async (command) => {
      if (command.includes('curl')) return {code: 0, output: 'STATUS=500'}
      const {status, stdout} = spawnSync('sh', ['-c', command.replaceAll(`${DATA_DIR}/parental`, file)],
        {encoding: 'utf8'})
      return {code: status, output: stdout}
    }}
    return (await tidyChannels({shell, readings})).hasBlocked
  }
  assert.equal(await answer(), false)
  fs.writeFileSync(file, 'limit=2\nunrated=0\n')
  assert.equal(await answer(), false)
  fs.writeFileSync(file, 'limit=2\nblocked=0123456789abcdef\n')
  assert.equal(await answer(), true)
  fs.rmSync(file)
  fs.mkdirSync(file)
  assert.equal(await answer(), true)
})

test('the installer adds the channels itself only when the box did not', async () => {
  for (const [isDone, before, hasBlocked] of [[true, 2], [false, 2], [true, 0], [false, 2, true], [false, 0, true]]) {
    const mapped = await mapperCalls({isDone, before, hasBlocked})
    assert.equal(mapped.calls, (isDone || hasBlocked) && before ? 0 : 1)
    assert.equal(mapped.found.channels, 2)
    assert.equal(mapped.found.tidy, isDone ? 200 : 409)
  }
})

test('a frequency that a person emptied is complete, one with a new channel is not', async () => {
  const muxes = [mux({uuid: 'a', tsid: 1, num_chn: 2}), mux({uuid: 'b', tsid: 2, num_chn: 0})]
  const services = [{multiplex_uuid: 'b', sid: 5}, {multiplex_uuid: 'b', sid: 6}]
  const client = clientOf({muxes, services})
  await assert.rejects(assertChannelsComplete({client}), /not in the channel list yet/)
  await assertChannelsComplete({client, offered: '9 2 5 0\n9 2 6 0\n'})
  await assert.rejects(assertChannelsComplete({client, offered: '9 2 5 0\n'}), /not in the channel list yet/)
  const frequency = 200000000
  await assertChannelsComplete({client, offered: `9 2 5 ${frequency}\n9 77 6 ${frequency}\n`})
  await assert.rejects(assertChannelsComplete({client, offered: `9 2 5 0\n9 77 6 ${frequency + 7000000}\n`}),
    /not in the channel list yet/)
  const nothing = clientOf({muxes: [muxes[1]], services})
  await assert.rejects(assertChannelsComplete({client: nothing, offered: '9 2 5 0\n9 2 6 0\n'}),
    /not in the channel list yet/)
})

const mux = (fields) => ({network_uuid: 'n', enabled: 1, onid: 9, scan_result: 1, scan_state: 0,
  num_svc: 2, iptv_url: `http://127.0.0.1:9990/mux/${fields.tsid}00000000`, ...fields})

const clientOf = ({muxes, services = [], total = () => 2, onMap = () => {}}) => ({call: async (path) => {
  if (path.startsWith('mpegts/network/grid')) {
    return {entries: [{uuid: 'n', networkname: 'Freetvbox', max_timeout: 20}]}
  }
  if (path.startsWith('mpegts/mux/grid')) return {entries: muxes}
  if (path.startsWith('mpegts/service/grid')) return {entries: services}
  if (path.startsWith('service/mapper/save')) onMap()
  if (path.startsWith('channel/grid')) return {entries: [], total: total()}
  return {entries: []}
}})

const mapperCalls = async ({isDone, before, hasBlocked = false}) => {
  const server = await fakeTvheadend({before})
  try {
    const found = await setUpTvheadend({tvhUrl: server.url, tunings: [], secrets: {}, timezone: 'Australia/Sydney',
      ui: {info: () => {}}, tidy: async () => ({status: isDone ? 200 : 409, isDone, hasBlocked})})
    return {calls: server.calls(), found}
  } finally {
    server.close()
  }
}

const fakeTvheadend = async ({before}) => {
  const {createServer} = await import('node:http')
  let calls = 0
  const client = clientOf({muxes: [mux({uuid: 'a', tsid: 1, num_chn: 2})],
    total: () => calls ? 2 : before, onMap: () => { calls += 1 }})
  const server = createServer(async (request, response) => {
    response.end(JSON.stringify(await client.call(request.url.replace('/api/', ''))))
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {url: `http://127.0.0.1:${server.address().port}`, calls: () => calls, close: () => {
    server.closeAllConnections()
    server.close()
  }}
}
