import {mkdirSync, readFileSync, writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {fileURLToPath} from 'node:url'
import {withSurfShow} from './surf-show.mjs'

const ROOT = fileURLToPath(new URL('../../', import.meta.url))

const SHOWN_VERSIONS = [
  ['0.29.1', '1.0.0'],
  ['0.31.0', '1.0.0'],
  ['0.30.1', '1.0.0'],
  ['0.32.0', '1.0.1'],
]

const withReleaseVersions = (source) => SHOWN_VERSIONS.reduce((text, [sample, shown]) => {
  if (!text.includes(sample)) throw new Error(`host-main.c changed: no sample version ${sample}`)
  return text.replaceAll(sample, shown)
}, source)

const PREVIOUS_VERSION = '.current = "1.0.0", .previous = "1.0.0",'
const UPDATES_PICTURE = '  capture(display, directory, "08ta-updates-current");\n'
const KEEP_PREVIOUS_VERSION = `  snprintf(updates.previous, sizeof updates.previous, "1.0.0");
  ui_set_updates(&updates);
`

const withNoPreviousVersionInPicture = (source) => {
  if ([PREVIOUS_VERSION, UPDATES_PICTURE].some((hook) => !source.includes(hook))) {
    throw new Error('host-main.c changed: update the updates picture hook')
  }
  return source
    .replace(PREVIOUS_VERSION, '.current = "1.0.0",')
    .replace(UPDATES_PICTURE, UPDATES_PICTURE + KEEP_PREVIOUS_VERSION)
}

const withOnlyReleaseVersions = (source) => {
  const old = source.match(/"[^"\n]*\b0\.\d{2,}\.\d+[^"\n]*"/)
  if (old) throw new Error(`host-main.c changed: an old version is left in ${old[0]}`)
  return source
}

const SHOWN_TEXT = [
  ['PopAsia Party with a very long programme title that keeps going', 'PopAsia Party'],
  ['Recorded Tuesday 9 December', 'Recorded Tuesday 8 December'],
  ['On now until 8:40 pm', 'On now until 8:40pm'],
  ['Tomorrow 6:00 pm', 'Tomorrow 6:00pm'],
  ['Thursday 9:30 pm', 'Thursday 9:30pm'],
  ['Saturday 11:00 am', 'Saturday 11:00am'],
  ['"10, 10 Bold, 10 Peach, Nickelodeon", "10", 4, 0, 0, 0, 0, 0, 0, 0}',
    '"10, 10 Bold, 10 Peach, Nickelodeon", "10", 4, 1, 4, 1, 90, 0, 0, 0}'],
]

const withShownText = (source) => SHOWN_TEXT.reduce((text, [sample, shown]) => {
  if (!text.includes(sample)) throw new Error(`host-main.c changed: no sample text "${sample}"`)
  return text.replaceAll(sample, shown)
}, source)

const LAST_CHECK = 'const int64_t checked = (int64_t)time(NULL) - 3600;'
const LAST_CHECK_ON_SAMPLE_CLOCK = `const int64_t real_now = (int64_t)time(NULL);
  const int64_t checked = real_now - (real_now - (SAMPLE_NOW - 3600)) % 86400;`

const withLastCheckOnSampleClock = (source) => {
  if (!source.includes(LAST_CHECK)) throw new Error('host-main.c changed: update the last check hook')
  return source.replace(LAST_CHECK, LAST_CHECK_ON_SAMPLE_CLOCK)
}

const INTRO_CAPTURE = `
static int capture_docs_intro_frames(lv_display_t *display, const char *directory) {
  ui_start_intro(0);
  const int frame_ms = 40;
  const int last_ms = ui_intro_duration_ms() - 200;
  for (int frame = 0; frame * frame_ms <= last_ms; frame++) {
    char name[32];
    snprintf(name, sizeof name, "intro-%03d", frame);
    capture_after(display, directory, name, frame == 0 ? 0 : frame_ms);
  }
  return 0;
}

`

const withIntroCapture = (source) => {
  const mainStart = 'int main(int argc, char **argv) {\n'
  const anchor = '  load_samples();\n  ui_recordings_set_disk(907);\n'
  if (!source.includes(mainStart) || !source.includes(anchor)) {
    throw new Error('host-main.c changed: update the intro capture hooks')
  }
  const call = '  if (getenv("FREETVBOX_INTRO_FRAMES")) return capture_docs_intro_frames(display, directory);\n'
  return source
    .replace(mainStart, `${INTRO_CAPTURE}${mainStart}`)
    .replace(anchor, `${call}${anchor}`)
}

const LAST_TV_SAMPLE =
  '    {72, "7two", "Now: Escape to the Country", "", "", UI_DEFINITION_SD, NOT_AIRING},\n'
const RADIO_SAMPLES = `    {28, "triple j", "Now: Mix Up with Kailyn Crabbe", "Next: triple j", "",
      UI_DEFINITION_SD, AIRING_TIMES(35, 120), 0, 0, 0, 0, 0, 1},
    {200, "Double J", "Now: Double J Nights", "Next: Overnights", "",
      UI_DEFINITION_SD, AIRING_TIMES(40, 180), 0, 0, 0, 0, 0, 1},
`

const RAIL_STEP = '  press(UI_KEY_DOWN, (int)section + radio_row + kids_row);\n'
const RAIL_STEP_WITH_GAMES = `  const int games_row = section > RAIL_RECORDINGS && text_shown(lv_screen_active(), "Games");
  press(UI_KEY_DOWN, (int)section + radio_row + kids_row + games_row);
`

const SETTINGS_GROUP_ANCHOR = 'enum settings_group {\n'
const SETTINGS_STEPS_HELPER = `static int rail_settings_steps(void) {
  const int radio_row = text_shown(lv_screen_active(), "Radio");
  const int games_row = text_shown(lv_screen_active(), "Games");
  const int kids_row = text_shown(lv_screen_active(), "Kids");
  return RAIL_SETTINGS + radio_row + games_row + kids_row;
}

static int rail_games_steps(void) {
  return 1 + text_shown(lv_screen_active(), "Radio");
}

`
const GAMES_AFTER_RECORDINGS = 'go_to_rail(RAIL_RECORDINGS);\n  press(UI_KEY_DOWN, 1);'
const SETTINGS_PLUS_GAMES_ROW = 'go_to_rail(RAIL_SETTINGS);\n  press(UI_KEY_DOWN, 1);\n'
const GAMES_MENU_OFF_AT_END = '  ui_set_game_files(NULL, 0);\n  ui_set_games_menu(0);\n  return failures;\n}'
const RADIO_START = '  load_radio_samples();\n  capture_radio_placement(display, directory);\n'
const RAW_SETTINGS_STEPS = '  press(UI_KEY_DOWN, RAIL_SETTINGS);\n'

const withRadioAndGamesOnTheRail = (source) => {
  const gamesAnchor = '  load_samples();\n  ui_recordings_set_disk(907);\n'
  const hooks = [LAST_TV_SAMPLE, gamesAnchor, RAIL_STEP, SETTINGS_GROUP_ANCHOR, GAMES_AFTER_RECORDINGS,
    SETTINGS_PLUS_GAMES_ROW, GAMES_MENU_OFF_AT_END, RADIO_START, RAW_SETTINGS_STEPS]
  if (hooks.some((hook) => !source.includes(hook))) {
    throw new Error('host-main.c changed: update the rail hooks')
  }
  return source
    .replace(LAST_TV_SAMPLE, LAST_TV_SAMPLE + RADIO_SAMPLES)
    .replace(gamesAnchor, `${gamesAnchor}  ui_set_games_menu(1);\n`)
    .replace(RAIL_STEP, RAIL_STEP_WITH_GAMES)
    .replace(SETTINGS_GROUP_ANCHOR, SETTINGS_STEPS_HELPER + SETTINGS_GROUP_ANCHOR)
    .replaceAll(GAMES_AFTER_RECORDINGS, `go_to_rail(RAIL_RECORDINGS);\n  press(UI_KEY_DOWN, rail_games_steps());`)
    .replaceAll(SETTINGS_PLUS_GAMES_ROW, 'go_to_rail(RAIL_SETTINGS);\n')
    .replace(GAMES_MENU_OFF_AT_END, GAMES_MENU_OFF_AT_END.replace('menu(0)', 'menu(1)'))
    .replace(RADIO_START, RADIO_START.replace('capture_radio_placement', 'ui_set_games_menu(1);\n  capture_radio_placement'))
    .split(RAW_SETTINGS_STEPS).join('  press(UI_KEY_DOWN, rail_settings_steps());\n')
}

const NEW_BOX_KIDS = `static void read_new_box_kids(struct ui_kids_rules *out) {
  *out = (struct ui_kids_rules){.opens = UI_KIDS_FIRST_OPENS};
}

static const struct ui_kids_handlers new_box_kids = {
  .read_rules = read_new_box_kids, .read_saved = read_new_box_kids};

`

const withKidsOnTheRail = (source) => {
  const mainStart = 'int main(int argc, char **argv) {\n'
  const samples = '  load_samples();\n  ui_recordings_set_disk(907);\n'
  const stopped = '  check_kids(display, directory);\n  check_player_stopped(display, directory);\n'
  const notices = '  capture_update_notices(display, directory);\n'
  if ([mainStart, samples, stopped, notices].some((hook) => !source.includes(hook))) {
    throw new Error('host-main.c changed: update the kids rail hooks')
  }
  const show = '  ui_set_kids_handlers(&new_box_kids);\n'
  return source
    .replace(mainStart, `${NEW_BOX_KIDS}${mainStart}`)
    .replace(samples, `${samples}${show}`)
    .replace(stopped, stopped.replace('  check_player', `${show}  check_player`))
    .replace(notices, `${show}${notices}`)
}

const PLAY_SCENES = `#define DOCS_RUNNER_METRES 2400
#define DOCS_RUNNER_LOW_FLYER 27
#define DOCS_RUNNER_CHAIN 20
#define DOCS_RUNNER_PLAY_MS 2920
#define DOCS_RACER_GEAR 4

static void stage_docs_runner(void) {
  struct runner_game *game = (struct runner_game *)runner_board_game();
  runner_start_phrases(game, 5, DOCS_RUNNER_METRES, DOCS_RUNNER_LOW_FLYER, DOCS_RUNNER_CHAIN);
  game->metre_points = game->score = DOCS_RUNNER_METRES;
  game->lives = RUNNER_START_LIVES;
  run_sprite_board_for(DOCS_RUNNER_PLAY_MS, 1);
  game_art_apply();
}

static void stage_docs_racer(void) {
  struct racer_game *game = racer_board_stage();
  game->distance = 712;
  game->gear = game->last_gear = DOCS_RACER_GEAR;
  game->throttle = racer_gear_share(DOCS_RACER_GEAR);
  game->bend_start = game->travelled - 100;
  game->bend_length = 300;
  game->bend_peak = 0.012f;
  place_thumb_car(game, 0, RACER_BLUE_CAR, 0, 16);
  place_thumb_car(game, 1, RACER_ORANGE_CAR, 2, 30);
  place_thumb_car(game, 2, RACER_BLUE_CAR, 0, 70);
  place_thumb_car(game, 3, RACER_CHIP, 1, 18);
  game->items[3].count = 5;
  game->items[3].turn = 5;
  game->items[3].spacing = 0.25f * racer_cruise_speed(game);
  run_sprite_board_for(THUMB_RACER_SETTLE_MS, 0);
  game_art_apply();
}

`

const PLAY_SCENE_HOOKS = [
  ['static void stage_thumb(int game) {\n', `${PLAY_SCENES}static void stage_thumb(int game) {\n`],
  ...['RUNNER', 'RACER'].map((game) => {
    const call = `if (game == ${game}_SPRITES_GAME) stage_${game.toLowerCase()}_thumb()`
    return [`${call};`, `${call}, stage_docs_${game.toLowerCase()}();`]
  }),
  [`  use_sprite_board_with_art();
  for (int game = 0; game < GAME_ART_GAMES; game++) {
    ui_games_play_built_in(game);
`, `  const int simple = env_is("FREETVBOX_MODE_THUMBS", "simple");
  use_sprite_board_with_art();
  for (int game = 0; game < GAME_ART_GAMES; game++) {
    set_game_choices(game, GAME_DIFFICULTY_NORMAL, simple, 1);
    ui_games_play_built_in(game);
`],
  ['snprintf(name, sizeof name, "thumb-%s", art_game_names[game]);',
    'snprintf(name, sizeof name, "%s-%s", simple ? "simple" : "thumb", art_game_names[game]);'],
]

const withPlayScenes = (source) => PLAY_SCENE_HOOKS.reduce((text, [hook, replacement]) => {
  if (!text.includes(hook)) throw new Error(`host-main.c changed: update the play scene hook "${hook}"`)
  return text.replace(hook, replacement)
}, source)

const RAIL_ENTRY_SHOWN = 'static int rail_entry_shown(int index) {\n'

const EVERY_MENU_ROW = `
void docs_show_every_menu_row(int every) {
  docs_every_menu_row = every;
  place_rail();
  lv_refr_now(NULL);
}
`

const withEveryMenuRow = (source) => {
  if (!source.includes(RAIL_ENTRY_SHOWN)) throw new Error('ui.c changed: update the menu row hook')
  const forced = `static int docs_every_menu_row;\n\n${RAIL_ENTRY_SHOWN}  if (docs_every_menu_row) return index >= 0;\n`
  return source.replace(RAIL_ENTRY_SHOWN, forced) + EVERY_MENU_ROW
}

const FRAME_WRITE = '  fwrite(composed_frame(), 1, pixel_bytes, file);\n'
const WRITE_BMP = 'static int write_bmp(const char *path) {\n'

const withEveryMenuRowInPictures = (source) => {
  if ([FRAME_WRITE, WRITE_BMP].some((hook) => !source.includes(hook))) {
    throw new Error('host-main.c changed: update the picture write hooks')
  }
  return source
    .replace(WRITE_BMP, `void docs_show_every_menu_row(int every);\n\n${WRITE_BMP}`)
    .replace(FRAME_WRITE, `  docs_show_every_menu_row(1);\n${FRAME_WRITE}  docs_show_every_menu_row(0);\n`)
}

const FRAME_LOADER = 'static void load_preview_frame(void) {\n'
const FRAME_PATH = '  const char *path = getenv("PREVIEW_FRAME");\n  FILE *file = path ? fopen(path, "rb") : NULL;\n'
const FRAME_LOADED = '  load_preview_frame();\n'
const FRAME_FILE_OPENED = '  if (!file) return 1;\n  uint8_t header[54]'
const SUBTITLE_FRAME = `static uint8_t *docs_scene_frame;
static uint8_t *docs_subtitle_frame;
static uint8_t *docs_film_frame;

static void docs_choose_frame(const char *path) {
  if (preview_frame != docs_scene_frame && preview_frame != docs_subtitle_frame &&
    preview_frame != docs_film_frame) return;
  uint8_t *chosen = strstr(path, "/subtitle-") ? docs_film_frame :
    strstr(path, "/30a-caption") ? docs_subtitle_frame : docs_scene_frame;
  preview_frame = chosen ? chosen : docs_scene_frame;
}

`
const LOAD_SCENE_FRAMES = `  load_preview_frame("PREVIEW_FILM_FRAME");
  docs_film_frame = preview_frame;
  preview_frame = NULL;
  load_preview_frame("PREVIEW_SUBTITLE_FRAME");
  docs_subtitle_frame = preview_frame;
  preview_frame = NULL;
  load_preview_frame("PREVIEW_FRAME");
  docs_scene_frame = preview_frame;
`

const withSubtitleScene = (source) => {
  if ([FRAME_LOADER, FRAME_PATH, FRAME_LOADED, FRAME_FILE_OPENED].some((hook) => !source.includes(hook))) {
    throw new Error('host-main.c changed: update the scene hooks')
  }
  return source
    .replace(FRAME_LOADED, LOAD_SCENE_FRAMES)
    .replace(FRAME_LOADER, `${SUBTITLE_FRAME}static void load_preview_frame(const char *name) {\n`)
    .replace(FRAME_PATH, FRAME_PATH.replace('"PREVIEW_FRAME"', 'name'))
    .replace(FRAME_FILE_OPENED, FRAME_FILE_OPENED.replace('return 1;\n', 'return 1;\n  docs_choose_frame(path);\n'))
}

const MEDIA_RUN = '  capture_your_media(display, directory);\n  load_samples();\n'

const withNoTvBehindMedia = (source) => {
  if (!source.includes(MEDIA_RUN)) throw new Error('host-main.c changed: update the your media hook')
  return source.replace(MEDIA_RUN, `  ui_stop_live();\n${MEDIA_RUN}`)
}

const STREAM_SAMPLES_COPY = '  memcpy(stream_channels, radio_samples, sizeof radio_samples);\n'
const SHORT_STATION_NAME = `  for (int i = 0; i < RADIO_SAMPLES; i++) {
    struct ui_channel *station = &stream_channels[i];
    if (station->number == 307) snprintf(station->name, sizeof station->name, "SBS PopAsia");
  }
`

const withShortStationName = (source) => {
  if (!source.includes(STREAM_SAMPLES_COPY)) throw new Error('stream-checks.h changed: update the station name hook')
  return source.replace(STREAM_SAMPLES_COPY, STREAM_SAMPLES_COPY + SHORT_STATION_NAME)
}

const [outDir] = process.argv.slice(2)
mkdirSync(outDir, {recursive: true})
const read = (path) => readFileSync(join(ROOT, path), 'utf8')
const PIP_CHANNELS = [
  ['#define PIP_BIG 7\n#define PIP_SMALL 24\n', '#define PIP_BIG 2\n#define PIP_SMALL 7\n'],
  ['"7 Sydney", "Now: Site Crew", "Next: Home and Away"', '"ABC TV", "Now: Back Roads", "Next: Gardening Australia"'],
  ['"ABC NEWS", "Now: ABC News Afternoons", "Next: ABC News at Five"',
    '"7 Sydney", "Now: Home and Away", "Next: The Chase Australia"'],
  ['"Site Crew"', '"Back Roads"'],
  ['"ABC News Afternoons"', '"Home and Away"'],
]

const withPipChannels = (source) => PIP_CHANNELS.reduce((text, [sample, shown]) => {
  if (!text.includes(sample)) throw new Error(`host-main.c changed: no picture in picture sample ${sample}`)
  return text.replaceAll(sample, shown)
}, source)

const hostMain = [withReleaseVersions, withNoPreviousVersionInPicture, withOnlyReleaseVersions, withShownText, withLastCheckOnSampleClock, withIntroCapture, withRadioAndGamesOnTheRail,
  withPlayScenes, withKidsOnTheRail, withEveryMenuRowInPictures, withSubtitleScene,
  withNoTvBehindMedia, withPipChannels]
  .reduce((source, change) => change(source), read('ui/host/host-main.c'))
writeFileSync(join(outDir, 'host-main.c'), hostMain)
writeFileSync(join(outDir, 'ui.c'), withEveryMenuRow(read('ui/ui.c')))
writeFileSync(join(outDir, 'guide-samples.h'), withSurfShow(read('ui/host/guide-samples.h')))
writeFileSync(join(outDir, 'stream-checks.h'), withShortStationName(read('ui/host/stream-checks.h')))
