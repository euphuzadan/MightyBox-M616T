import {readFileSync, readdirSync} from 'node:fs'

const partOfAScreen = {
  ui_banner_spinner_shown: 'live TV', ui_goal_duration_ms: 'screensaver',
  ui_box_message_showing: 'a message over any page',
  ui_game_board_showing: 'game', ui_game_built_in_showing: 'game',
  ui_game_file_showing: 'game', ui_game_intro_showing: 'game cover',
  ui_game_load_chips_shown: 'game', ui_game_load_showing: 'game', ui_game_options_showing: 'game',
  ui_game_players_showing: 'game cover', ui_game_players_difficulty_showing: 'game cover',
  ui_game_tip_showing: 'game', ui_games_intro_open: 'game cover', ui_guide_sheet_on_first_choice: 'programme', ui_guide_summary_shown: 'guide',
  ui_kids_warning_showing: 'kids menu', ui_kids_head_message_showing: 'kids menu',
  ui_kids_intro_showing: 'kids menu', ui_live_details_showing: 'live TV',
  ui_live_info_picture_shown: 'live TV', ui_lock_screen_showing: 'lock page',
  ui_media_in_folder: 'your media', ui_media_sheet_open: 'ui_recordings_choices_open',
  ui_pip_open: 'live TV', ui_radio_showing: 'radio', ui_recordings_in_folder: 'recordings',
  ui_recordings_page_showing: 'recordings', ui_scheduled_in_folder: 'scheduled',
  ui_scheduled_options_open: 'ui_scheduled_sheet_open',
  ui_screensaver_score_showing: 'screensaver',
  ui_screensaver_showing: 'the page under it counts, and the first key only ends it',
  ui_scroll_thumb_shown: 'scroll bar', ui_search_typing: 'ui_search_showing',
  ui_search_on_results: 'ui_search_showing', ui_voice_undo_showing: 'ui_voice_busy',
  ui_seek_picture_showing: 'recording', ui_status_detail_open: 'settings',
  ui_still_there_on_top: 'a notice, which is a question',
  ui_stream_silent_showing: 'live TV', ui_up_next_counting: 'ui_up_next_showing',
  ui_welcome_hint_showing: 'ui_welcome_playing'
}
const notAScreen = /^ui_(games_\w+_shown|games_search_offered|games_menu_shown|logos_shown|subtitles_offered|tempo_offered|update_offered|show_now_playing|on_menu_screen|settings_on_\w+)$/

const main = () => {
  const detection = ['ui/ui_agent.c', 'ui/ui.c'].map(read).join('\n')
  const overlays = overlayFunctions()
  const missing = overlays.filter((name) =>
    !(name in partOfAScreen) && !notAScreen.test(name) && !agentCode(detection).includes(`${name}()`))
  const sections = enumValues(read('ui/ui.c'), 'enum section').filter((name) => name !== 'SECTION_COUNT')
  const unclassed = sections.filter((name) => !detection.includes(`[${name}] = UI_AGENT_SCREEN_`))
  missing.forEach((name) => console.log(`FAIL agent screens: ${name} shows a page that ` +
    'ui/ui_agent.c does not know. Give it a screen in ui/ui_agent_rules.h and a class in the ' +
    'table, or list it in this test as part of a screen'))
  unclassed.forEach((name) => console.log(`FAIL agent screens: ${name} has no menu page class`))
  if (overlays.length < 60) console.log(`FAIL agent screens: found only ${overlays.length} pages`)
  if (missing.length || unclassed.length || overlays.length < 60) process.exit(1)
  console.log(`agent screens: ${overlays.length} pages classed`)
}

const agentCode = (source) => source.slice(source.indexOf('enum ui_agent_screen ui_agent_screen_now'))

const overlayFunctions = () => {
  const headers = readdirSync('ui').filter((name) => name.endsWith('.h')).map((name) => read(`ui/${name}`))
  const pattern = /\bint (ui_\w+_(?:showing|shown|open|typing|playing|in_use|running|busy|offered|counting|in_folder|on_[a-z_]+)|ui_\w*_on_menu_screen|ui_recordings_on_[a-z]+)\(void\)/g
  return [...new Set(headers.flatMap((text) => [...text.matchAll(pattern)].map(([, name]) => name)))]
}

const enumValues = (source, start) => {
  const from = source.indexOf(`${start} {`)
  return source.slice(from, source.indexOf('}', from)).match(/\b[A-Z_]{4,}\b/g)
}

const read = (path) => readFileSync(path, 'utf8')

main()
