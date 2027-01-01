import assert from 'node:assert/strict'

const UUID = '[0-9a-f]{32}'
const ALLOWED = [
  'tvheadend GET /api/(serverinfo|channel/grid|channeltag/grid|epg/events/(grid|load))',
  'tvheadend GET /api/dvr/(entry/grid(_upcoming|_finished)?|autorec/grid|config/grid)',
  'tvheadend GET /api/config/load',
  'tvheadend POST /api/(idnode/(save|delete)|dvr/(entry/(create_by_event|stop)|autorec/create))',
  'freetvboxd GET /(status|network|signal/groups|settings|streams|favourites|reminders|agents)',
  'freetvboxd GET /(channels/hidden|schedule/(clashes|stopping|priority)|refresh/schedule)',
  'freetvboxd GET /(parental/locked|recordings/deleted|media/places|power/wake|power/standby)',
  'freetvboxd GET /key/(volup|voldown|mute)(/answer)?',
  'freetvboxd GET /agent/(state|recording-states|screen.bmp)',
  'freetvboxd POST /agents(/check)?',
  'freetvboxd DELETE /agents/[0-9a-f]{16}',
  'freetvboxd POST /agent/(play|playback|standby|key|message)',
  'freetvboxd POST /(media/list|reminders|sleep-timer|streams/(check|add))',
  'freetvboxd POST /schedule/by-time(/check)?',
  'freetvboxd PATCH /settings',
  'freetvboxd PUT /favourites',
  'freetvboxd DELETE /(sleep-timer|reminders/\\d+)',
  `freetvboxd POST /recordings/deleted/${UUID}(/restore)?`,
  'freetvboxd GET /tuner-sharing',
].map((pattern) => new RegExp(`^${pattern}$`))
const STARTUP = /\/api\/(config\/save|satips\/|access\/entry\/|status\/subscriptions|mpegts\/)/
const SECRETS = /ftb_agent_|"pin"|password|ssid|"mac"|you@example|100\.111|127\.0\.0\.1|"account"/i

export const assertOnlyAllowed = async (mcp) => {
  const wrong = (await mcp.seen()).filter((line) => !STARTUP.test(line) &&
    !ALLOWED.some((rule) => rule.test(line)))
  assert.deepEqual([...new Set(wrong)], [])
}

export const assertNoSecrets = (answer) => assert.doesNotMatch(JSON.stringify(answer), SECRETS)
