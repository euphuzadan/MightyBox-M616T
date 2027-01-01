import {after, before, beforeEach, test} from 'node:test'
import assert from 'node:assert/strict'
import {assertNoSecrets, assertOnlyAllowed} from './mcp-allowed.mjs'
import {startMcp} from './mcp-client.mjs'
import {problemsOf} from './mcp-schema.mjs'

const REST = {standby: false, screen: 'live_tv', kids_menu: false, kids_unlocked: false,
  game_open: false, playing: null, in_use: true, pressed_seconds_ago: 12, sleep_timer_minutes_left: 0}
let mcp

before(async () => { mcp = await startMcp() })
beforeEach(async () => {
  await mcp.newKey('Claude Code')
  await mcp.setTv(REST)
})
after(() => mcp?.stop())

const code = async (name, input) => (await mcp.call(name, input)).code
const lastCall = async (path) => (await mcp.calls()).findLast((call) => call.path === path)
const channelUuid = async (number) => {
  const {channels} = await mcp.call('whats_on', {limit: 50})
  return channels.find((channel) => channel.number === number).channel
}

test('the list of actions keeps the rules for names, texts and fields', async () => {
  const {result: {tools}} = await mcp.modern('tools/list')
  assert.equal(tools.length, 21)
  assert.deepEqual((await mcp.modern('tools/list')).result.tools, tools)
  for (const {name, title, description, inputSchema, annotations, _meta: meta} of tools) {
    assert.match(name, /^[a-z0-9_]{1,40}$/)
    assert.ok(title && description.length < 600)
    assert.equal(inputSchema.additionalProperties, false)
    assert.doesNotMatch(JSON.stringify(inputSchema), /\$ref|\$schema|anyOf|oneOf|allOf/)
    for (const [field, schema] of Object.entries(inputSchema.properties)) {
      assert.match(field, /^[a-z0-9_]{1,64}$/)
      assert.ok(!/pin|password|token|key_id/.test(field), field)
      assert.ok(schema.description, `${name}.${field}`)
      if ('default' in schema) {
        assert.deepEqual(problemsOf({schema, value: schema.default}), [], `${name}.${field}`)
      }
    }
    const reads = annotations.readOnlyHint
    assert.equal('destructiveHint' in annotations, !reads)
    assert.equal(meta?.['anthropic/requiresUserInteraction'],
      name === 'delete_recording' ? true : undefined)
  }
  const flagged = (flag) => tools.filter(({annotations}) => annotations[flag])
    .map(({name}) => name)
  assert.deepEqual(flagged('readOnlyHint'), ['whats_on', 'search_guide', 'list_bookings',
    'list_recordings', 'list_own_media', 'tv_state', 'box_status'])
  assert.deepEqual(flagged('destructiveHint'),
    ['change_booking', 'delete_recording', 'press_key'])
  assert.deepEqual(flagged('openWorldHint'), ['whats_on', 'search_guide', 'list_bookings',
    'list_recordings', 'list_own_media', 'tv_state', 'add_stream'])
})

test('tv_state tells what plays, and a dead station', async () => {
  await mcp.setTv({screen: 'radio', playing: {kind: 'stream', state: 'not_playing',
    title: 'Surf FM', message: "This station isn't playing right now.", position_seconds: 90, length_seconds: 0}})
  const state = await mcp.call('tv_state')
  assert.deepEqual([state.power, state.screen, state.playing.state, state.playing.message,
    state.playing.position_minutes], ['on', 'radio', 'not_playing',
    "This station isn't playing right now.", 1.5])
  assertNoSecrets(state)
  await mcp.setTv({standby: true, playing: null})
  const resting = await mcp.call('tv_state', {picture: true})
  assert.deepEqual([resting.power, resting.playing, resting.picture], ['standby', null, undefined])
  assert.match(resting.note, /standby/)
})

test('a picture of the TV is a JPEG, refused on private pages and with the kids menu', async () => {
  const {picture} = await mcp.call('tv_state', {picture: true})
  assert.deepEqual([picture.type, picture.mimeType], ['image', 'image/jpeg'])
  assert.equal(Buffer.from(picture.data, 'base64').readUInt16BE(), 0xffd8)
  await mcp.setTv({screen: 'private'})
  assert.equal(await code('tv_state', {picture: true}), 'private_screen')
  assert.equal((await mcp.call('tv_state')).screen, 'private')
  await mcp.setTv({screen: 'live_tv', kids_menu: true})
  assert.equal(await code('tv_state', {picture: true}), 'kids_menu_open')
  assert.equal((await mcp.call('tv_state')).kids_menu_open, true)
  await mcp.setTv({kids_unlocked: true})
  assert.equal(await code('tv_state', {picture: true}), 'kids_menu_showing')
  assert.equal(await code('press_key', {key: 'back'}), 'kids_menu_showing')
  assert.equal((await mcp.call('tv_state')).kids_menu_locked, undefined)
  await mcp.setTv({kids_unlocked: false})
  await mcp.setTv({kids_menu: false})
  await mcp.fixBox({path: '/agent/screen.bmp', status: 200, body: {}})
  assert.equal(await code('tv_state', {picture: true}), 'no_picture')
  await mcp.fixBox({path: '/agent/screen.bmp'})
  for (let count = 0; count < 2; count++) await mcp.call('tv_state', {picture: true})
  assert.equal(await code('tv_state', {picture: true}), 'slow_down')
})

test('play_on_tv plays each kind and names the agent', async () => {
  await mcp.setTv({standby: true})
  const channel = await mcp.call('play_on_tv', {channel: 'ABC'})
  assert.deepEqual([channel.woke, channel.channel.number, channel.playing.title],
    [true, 2, 'ABC TV'])
  assert.equal((await lastCall('/agent/play')).body.by, 'Claude Code')
  const {recordings: [recording]} = await mcp.call('list_recordings')
  const played = await mcp.call('play_on_tv', {recording_id: recording.recording_id,
    from_start: true})
  assert.deepEqual([played.woke, played.replaced, played.playing.kind],
    [false, 'ABC TV', 'recording'])
  assert.equal((await lastCall('/agent/play')).body.from_start, true)
  assert.equal((await mcp.call('play_on_tv', {stream_id: 'stream-00000000000000a0'})).playing.kind,
    'stream')
  assert.equal((await mcp.call('play_on_tv', {media_place: 'usb-1',
    media_path: 'Holiday%20%26%20beach.mkv'})).playing.kind, 'media')
  assert.equal((await mcp.call('play_on_tv', {game: 'golf'})).playing, null)
  const open = await mcp.call('play_on_tv', {game: 'snake'})
  assert.equal(open.code, 'game_open')
  assert.equal((await mcp.call('play_on_tv', {channel: '9'})).playing.kind, 'channel')
})

test('play_on_tv refuses what is wrong, gone or closed', async () => {
  for (const input of [{}, {channel: '2', game: 'golf'}, {media_place: 'usb-1'},
    {media_path: 'x'}, {channel: '2', from_start: true}, {recording_id: 'x'},
    {stream_id: 'stream-1'}, {game: 'doom'}, {channel: '2', pin: '1234'}]) {
    assert.equal(await code('play_on_tv', input), 'bad_input', JSON.stringify(input))
  }
  assert.equal(await code('play_on_tv', {channel: 'nowhere'}), 'no_channel')
  assert.equal(await code('play_on_tv', {recording_id: 'f'.repeat(32)}), 'no_recording')
  assert.equal(await code('play_on_tv', {stream_id: 'stream-00000000000000ff'}), 'no_stream')
  assert.equal(await code('play_on_tv', {media_place: 'usb-9', media_path: 'x'}), 'place_gone')
  const codec = await mcp.call('play_on_tv', {media_place: 'usb-1', media_path: 'old.avi'})
  assert.deepEqual([codec.code, codec.message],
    ['cannot_play', 'The box cannot play this (video_codec).'])
  await mcp.setTv({kids_menu: true})
  assert.equal(await code('play_on_tv', {channel: '2'}), 'kids_menu_open')
  await mcp.setTv({kids_unlocked: true, game_open: false})
  assert.equal((await mcp.call('play_on_tv', {channel: '2'})).playing.kind, 'channel')
  await mcp.setTv({kids_unlocked: false})
})

test('parental controls stop a channel and a recording before the TV gets them', async () => {
  const uuid = await channelUuid(7)
  const {recordings: [{recording_id: recording}]} = await mcp.call('list_recordings')
  const lock = (id, locked) => mcp.json(`${mcp.box}/mock/parental?uuid=${id}&locked=${locked}`)
  const plays = async () => (await mcp.calls()).filter(({path}) => path === '/agent/play').length
  const before = await plays()
  for (const [id, input] of [[uuid, {channel: '7'}], [recording, {recording_id: recording}]]) {
    await lock(id, 1)
    assert.equal(await code('play_on_tv', input), 'blocked')
    await lock(id, 0)
  }
  await mcp.fixBox({path: '/parental/locked', status: 503})
  assert.equal(await code('play_on_tv', {channel: '7'}), 'blocked')
  await mcp.fixBox({path: '/parental/locked'})
  assert.equal(await plays(), before)
})

test('control_playback pauses, plays, skips, stops and changes the volume', async () => {
  assert.equal(await code('control_playback', {do: 'pause'}), 'nothing_plays')
  await mcp.call('play_on_tv', {channel: '2'})
  assert.equal((await mcp.call('control_playback', {do: 'pause'})).playing.paused, true)
  assert.equal((await mcp.call('control_playback', {do: 'pause'})).playing.paused, true)
  assert.equal((await mcp.call('control_playback', {do: 'play'})).playing.paused, false)
  await mcp.call('control_playback', {do: 'skip', seconds: -90})
  assert.deepEqual((await lastCall('/agent/playback')).body, {do: 'skip', seconds: -90})
  assert.equal((await mcp.call('control_playback', {do: 'stop'})).playing, null)
  await mcp.call('play_on_tv', {stream_id: 'stream-00000000000000a0'})
  assert.equal(await code('control_playback', {do: 'pause'}), 'cannot_pause')
  const presses = async () => (await mcp.seen())
    .filter((line) => /\/key\/volup(\/answer)?$/.test(line)).length
  const before = await presses()
  assert.equal((await mcp.call('control_playback', {do: 'volume_up', steps: 3})).sent, true)
  assert.equal(await presses(), before + 3)
  assert.equal((await mcp.seen()).at(-1), 'freetvboxd GET /key/volup/answer')
  assert.equal((await mcp.call('control_playback', {do: 'mute'})).sent, true)
  await mcp.fixBox({path: '/key/voldown/answer', status: 503})
  assert.equal(await code('control_playback', {do: 'volume_down'}), 'no_volume')
  await mcp.fixBox({path: '/key/voldown/answer'})
  for (const input of [{}, {do: 'skip'}, {do: 'skip', seconds: 0}, {do: 'skip', seconds: 7201},
    {do: 'play', seconds: 5}, {do: 'mute', steps: 2}, {do: 'rewind'}]) {
    assert.equal(await code('control_playback', input), 'bad_input', JSON.stringify(input))
  }
})

test('set_power wakes, counts down to standby and sets the timer', async () => {
  const counting = await mcp.call('set_power', {state: 'standby'})
  assert.deepEqual([counting.power, counting.standby_in_seconds], ['on', 60])
  await mcp.setTv({in_use: false})
  assert.equal((await mcp.call('set_power', {state: 'standby', tv: false})).power, 'standby')
  assert.equal((await lastCall('/agent/standby')).body.tv, false)
  assert.equal(await code('set_power', {sleep_timer_minutes: 30}), 'box_in_standby')
  const woken = await mcp.call('set_power', {state: 'on', sleep_timer_minutes: 60})
  assert.deepEqual([woken.power, woken.sleep_timer_minutes_left], ['on', 60])
  assert.equal((await mcp.call('set_power', {sleep_timer_minutes: 0})).sleep_timer_minutes_left, 0)
  await mcp.setTv({kids_menu: true})
  assert.equal(await code('set_power', {state: 'on'}), 'kids_menu_open')
  for (const input of [{}, {tv: true}, {state: 'off'}, {sleep_timer_minutes: 45},
    {state: 'standby', sleep_timer_minutes: 30}]) {
    assert.equal(await code('set_power', input), 'bad_input', JSON.stringify(input))
  }
})

test('show_message sends one clean line with the name of the agent', async () => {
  assert.equal((await mcp.call('show_message', {text: 'Dinner\nis\u0000 \u202eready'
    .replace('\u0000', '\u0007')})).shown, true)
  assert.deepEqual((await lastCall('/agent/message')).body,
    {text: 'Dinner is ready', seconds: 8, by: 'Claude Code'})
  await mcp.setTv({screen: 'private'})
  assert.equal(await code('show_message', {text: 'x'}), 'private_screen')
  await mcp.setTv({standby: true})
  assert.equal(await code('show_message', {text: 'x'}), 'box_in_standby')
  for (const input of [{}, {text: ''}, {text: '\n\n'}, {text: 'x'.repeat(101)},
    {text: 'x', seconds: 4}]) {
    assert.equal(await code('show_message', input), 'bad_input', JSON.stringify(input))
  }
  for (let count = 0; count < 3; count++) await mcp.call('show_message', {text: 'x'})
  assert.equal(await code('show_message', {text: 'x'}), 'slow_down')
})

test('press_key presses the keys of the list on open screens only', async () => {
  for (const key of ['up', 'down', 'left', 'right', 'ok', 'back', 'exit', 'guide', 'info',
    'channel_up', 'channel_down']) {
    assert.equal((await mcp.call('press_key', {key})).pressed, key)
  }
  for (const key of ['1', 'red', 'menu', 'record', 'power', 'text', 'mic', '0xd900', 'OK']) {
    assert.equal(await code('press_key', {key}), 'bad_input', key)
  }
  for (const screen of ['recordings', 'games', 'your_media', 'menu', 'private']) {
    await mcp.setTv({screen})
    assert.equal(await code('press_key', {key: 'ok'}), 'key_refused', screen)
  }
})

test('the box can refuse each TV action, and each code has its words', async () => {
  for (const [status, refusal] of [[403, 'kids_menu_open'], [403, 'kids_menu_showing'], [409, 'box_in_standby'],
    [409, 'updating'], [409, 'private_screen'], [503, 'box_busy'], [409, 'agents_off']]) {
    const body = {error: 'Words of the box', code: refusal}
    for (const [path, name, input] of [['/agent/key', 'press_key', {key: 'up'}],
      ['/agent/playback', 'control_playback', {do: 'stop'}], ['/agent/state', 'tv_state', {}]]) {
      await mcp.fixBox({path, status, body})
      const {code: found, message} = await mcp.call(name, input)
      assert.equal(found, refusal)
      assert.ok(message.length > 20 && message !== 'Words of the box')
      await mcp.fixBox({path})
    }
  }
})

test('the log names the agent, the action and the code, and nothing else', async () => {
  await mcp.call('press_key', {key: 'up'})
  await mcp.call('play_on_tv', {channel: 'nowhere at all'})
  await mcp.call('tv_state')
  assert.match(mcp.log(), /WEB AGENT NAME=Claude Code ACTION=press_key RESULT=ok/)
  assert.match(mcp.log(), /ACTION=play_on_tv RESULT=no_channel/)
  assert.doesNotMatch(mcp.log(), /nowhere at all|ftb_agent_|ACTION=tv_state/)
})

test('the calls of these actions stay on the list of allowed routes', () => assertOnlyAllowed(mcp))
