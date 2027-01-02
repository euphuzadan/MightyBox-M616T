#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "fonts.h"

#define CAPTION_TEXT 256
#define CAPTION_ROWS 4
#define CAPTION_FONT_SIZE ui_px(34)
#define CAPTION_LARGE_FONT_SIZE ui_px(44)
#define CAPTION_MAX_WIDTH ui_px(1040)
#define CAPTION_PAD_X ui_px(28)
#define CAPTION_PAD_Y ui_px(12)
#define CAPTION_RADIUS ui_px(14)
#define CAPTION_LINE_SPACE ui_px(2)
#define CAPTION_SCALE_PERCENT 130
#define CAPTION_YELLOW 0xffdd33
#define CAPTION_EDGE_COPIES 9
#define CAPTION_EDGE_PAD ui_px(2)
#define PREVIEW_HEIGHT ui_px(190)
#define PREVIEW_TOP 0x2c4660
#define PREVIEW_BOTTOM 0xc4ccd2
#define PREVIEW_MAX_WIDTH ui_px(840)
#define PREVIEW_TEXT "Subtitles look like this,\nover the bottom of the picture"
#define SHEET_WIDTH ui_px(600)
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROW_WIDTH (SHEET_WIDTH - ui_px(40))
#define SHEET_GAP ui_px(6)
#define DOT_SIZE ui_px(12)
#define SHEET_ROW_PITCH (SHEET_ROW_HEIGHT + SHEET_GAP)
#define SHEET_SHOWN_ROWS 8
#define SHEET_LIST_HEIGHT (SHEET_SHOWN_ROWS * SHEET_ROW_PITCH - SHEET_GAP)
#define AUDIO_HEADING_SPACE ui_px(10)
#define SHEET_LIST_SLACK ui_px(20)

struct caption_view {
  lv_obj_t *box;
  lv_obj_t *edges[CAPTION_EDGE_COPIES];
  lv_obj_t *label;
  int max_width;
};

static const int edge_offsets[CAPTION_EDGE_COPIES][2] = {
  {2, 2}, {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1},
};

static struct ui_subtitle_handlers handlers;
static struct ui_subtitle_style style;
static struct ui_audio_choices choices;
static struct ui_subtitle_tracks tracks;
static int subtitles_on;
static int subtitles_expected;
static int stream_reported;
static int prefer_audio_description;
static enum ui_media watched_media = UI_MEDIA_CHANNEL;
static lv_font_t *caption_font;
static lv_font_t *caption_large_font;
static struct caption_view caption;
static struct caption_view preview;
static lv_obj_t *sheet_title;
static char caption_text[CAPTION_TEXT];
static char caption_source[CAPTION_TEXT];
static int caption_bottom;
static int caption_allowed;
static lv_obj_t *tint;
static lv_obj_t *sheet;
static lv_obj_t *sheet_list;
static lv_obj_t *subtitles_heading;
static lv_obj_t *subtitles_row;
static lv_obj_t *subtitle_rows[UI_SUBTITLE_TRACK_LIMIT];
static lv_obj_t *audio_heading;
static lv_obj_t *track_rows[UI_AUDIO_LIMIT];
static int sheet_open;
static int sheet_focus;

static void build_caption_view(lv_obj_t *parent, struct caption_view *view);
static void apply_style(struct caption_view *view);
static void set_caption_text(struct caption_view *view, const char *text);
static int boxed(void);
static int rounded(void);
static lv_opa_t box_opacity(void);
static const lv_font_t *current_font(void);
static int scaled(int value);
static void load_caption_fonts(void);
static void refresh_preview(void);
static int audio_shown(void);
static int tracks_listed(void);
static int sheet_offered(void);
static int current_focus(void);
static int subtitles_available(void);
static void build_sheet(lv_obj_t *screen);
static lv_obj_t *build_sheet_heading(const char *title);
static lv_obj_t *build_sheet_row(const char *title);
static void add_dot(lv_obj_t *row);
static void refresh_caption(void);
static void fit_caption_to_span(void);
static void arrange_caption(const char *text, char *out, size_t size);
static int split_rows(const char *text, char rows[CAPTION_ROWS][CAPTION_TEXT]);
static int keeps_broadcast_rows(char rows[CAPTION_ROWS][CAPTION_TEXT], int count);
static void balance(const char *paragraph, char *out, size_t size);
static int text_width(const char *text, size_t length);
static int word_count(const char *text);
static int handle_sheet_key(enum ui_key key);
static void act_on_sheet_row(void);
static void choose_subtitles(int row);
static void choose_audio(int track);
static void move_sheet_focus(int delta);
static int first_focus(void);
static int last_focus(void);
static int sheet_list_height(void);
static void refresh_sheet(void);
static void refresh_track_row(lv_obj_t *row, const char *name, int chosen, int focused);
static void show_when(lv_obj_t *object, int shown);
static void scroll_to_focus(void);
static lv_obj_t *focused_row(void);
static void follow_choices(void);
static void toggle_from_key(void);
static const char *no_subtitles_text(void);
static void set_subtitles(int enabled);

void ui_set_subtitle_handlers(const struct ui_subtitle_handlers *subtitle_handlers) {
  handlers = *subtitle_handlers;
}

void ui_set_subtitle_settings(int subtitles, int prefer_description) {
  subtitles_on = subtitles != 0;
  prefer_audio_description = prefer_description != 0;
  ui_settings_show_subtitles();
  refresh_caption();
}

void ui_set_subtitle_style(const struct ui_subtitle_style *next) {
  style = *next;
  if (style.size < 0 || style.size >= UI_SUBTITLE_SIZE_COUNT) style.size = UI_SUBTITLE_STANDARD;
  if (style.colour < 0 || style.colour >= UI_SUBTITLE_COLOUR_COUNT) {
    style.colour = UI_SUBTITLE_WHITE;
  }
  if (style.background < 0 || style.background >= UI_SUBTITLE_BACKGROUND_COUNT) {
    style.background = UI_SUBTITLE_BOX;
  }
  apply_style(&caption);
  caption_source[0] = 0;
  refresh_preview();
  ui_settings_show_subtitles();
}

void ui_player_set_audio_choices(const struct ui_audio_choices *next) {
  const int report_missed = next->stream_known && !stream_reported;
  if (!report_missed && !memcmp(next, &choices, sizeof choices)) return;
  const int offered_before = ui_subtitles_offered();
  choices = *next;
  if (choices.stream_known) stream_reported = 1;
  if (choices.count > UI_AUDIO_LIMIT) choices.count = UI_AUDIO_LIMIT;
  follow_choices();
  refresh_caption();
  if (ui_subtitles_offered() != offered_before) ui_banner_hints_changed();
}

void ui_player_set_subtitle_tracks(const struct ui_subtitle_tracks *next) {
  tracks = *next;
  if (tracks.count > UI_SUBTITLE_TRACK_LIMIT) tracks.count = UI_SUBTITLE_TRACK_LIMIT;
  follow_choices();
}

void ui_show_caption(const char *text) {
  if (!strcmp(text, caption_source)) {
    refresh_caption();
    return;
  }
  snprintf(caption_source, sizeof caption_source, "%s", text);
  char arranged[CAPTION_TEXT];
  arrange_caption(text, arranged, sizeof arranged);
  if (!strcmp(arranged, caption_text)) {
    refresh_caption();
    return;
  }
  snprintf(caption_text, sizeof caption_text, "%s", arranged);
  set_caption_text(&caption, caption_text);
  refresh_caption();
}

int ui_captions_wanted(void) {
  return subtitles_on && ui_watching();
}

void ui_subtitles_create(lv_obj_t *screen) {
  caption_bottom = SCREEN_HEIGHT - SCREEN_PAD;
  load_caption_fonts();
  build_caption_view(screen, &caption);
  lv_obj_add_flag(caption.box, LV_OBJ_FLAG_HIDDEN);
  build_sheet(screen);
}

int ui_subtitles_handle_key(enum ui_key key, enum ui_media media) {
  watched_media = media;
  if (sheet_open) return handle_sheet_key(key);
  if (key != UI_KEY_TEXT) return 0;
  toggle_from_key();
  return 1;
}

int ui_subtitles_offered(void) {
  return subtitles_available() || choices.count > 1;
}

void ui_subtitles_expect(int offered) {
  subtitles_expected = offered != 0;
  stream_reported = 0;
}

int ui_subtitles_open_sheet(enum ui_media media) {
  watched_media = media;
  if (!sheet_offered()) {
    toggle_from_key();
    return 0;
  }
  sheet_open = 1;
  sheet_focus = current_focus();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
  refresh_sheet();
  lv_obj_update_layout(sheet);
  lv_obj_scroll_to_y(sheet_list, 0, LV_ANIM_OFF);
  ui_scroll_row_into_view_now(sheet_list, focused_row());
  refresh_caption();
  return 1;
}

void ui_subtitles_close_sheet(void) {
  sheet_open = 0;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  refresh_caption();
}

int ui_subtitles_sheet_open(void) {
  return sheet_open;
}

void ui_subtitles_place(int bottom, int allowed) {
  caption_bottom = bottom;
  caption_allowed = allowed;
  refresh_caption();
}

void ui_subtitles_refresh(void) {
  refresh_caption();
}

int ui_subtitles_area(lv_area_t *area) {
  return ui_object_area(caption.box, area);
}

int ui_subtitles_bottom(void) {
  return caption_bottom;
}

int ui_subtitles_on(void) {
  return subtitles_on;
}

int ui_subtitles_prefer_description(void) {
  return prefer_audio_description;
}

void ui_subtitles_set_on(int enabled) {
  set_subtitles(enabled);
}

void ui_subtitles_set_prefer_description(int enabled) {
  prefer_audio_description = enabled != 0;
  if (handlers.set_prefer_audio_description) {
    handlers.set_prefer_audio_description(prefer_audio_description);
  }
}

const struct ui_subtitle_style *ui_subtitles_style(void) {
  return &style;
}

void ui_subtitles_set_style(const struct ui_subtitle_style *next) {
  ui_set_subtitle_style(next);
  if (handlers.set_subtitle_style) handlers.set_subtitle_style(&style);
}

const char *ui_subtitles_sheet_title(void) {
  if (choices.subtitles_available && audio_shown()) return "Audio and subtitles";
  return choices.subtitles_available ? "Subtitles" : "Audio";
}

lv_obj_t *ui_subtitles_preview_create(lv_obj_t *parent, int width) {
  lv_obj_t *stage = lv_obj_create(parent);
  lv_obj_remove_style_all(stage);
  lv_obj_set_size(stage, width, PREVIEW_HEIGHT);
  lv_obj_set_style_radius(stage, CARD_RADIUS, 0);
  lv_obj_set_style_clip_corner(stage, 1, 0);
  lv_obj_set_style_bg_opa(stage, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(stage, lv_color_hex(PREVIEW_TOP), 0);
  lv_obj_set_style_bg_grad_color(stage, lv_color_hex(PREVIEW_BOTTOM), 0);
  lv_obj_set_style_bg_grad_dir(stage, LV_GRAD_DIR_VER, 0);
  lv_obj_remove_flag(stage, LV_OBJ_FLAG_SCROLLABLE);
  load_caption_fonts();
  build_caption_view(stage, &preview);
  refresh_preview();
  return stage;
}

static void build_caption_view(lv_obj_t *parent, struct caption_view *view) {
  view->box = lv_obj_create(parent);
  lv_obj_remove_style_all(view->box);
  lv_obj_set_size(view->box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(view->box, lv_color_hex(COLOUR_BG), 0);
  lv_obj_remove_flag(view->box, LV_OBJ_FLAG_SCROLLABLE);
  view->max_width = CAPTION_MAX_WIDTH;
  for (int i = 0; i < CAPTION_EDGE_COPIES; i++) {
    view->edges[i] = ui_text(view->box, caption_font, 0x000000, "");
    lv_obj_add_flag(view->edges[i], LV_OBJ_FLAG_FLOATING);
  }
  view->label = ui_text(view->box, caption_font, 0xffffff, "");
  for (int i = 0; i <= CAPTION_EDGE_COPIES; i++) {
    lv_obj_t *text = i < CAPTION_EDGE_COPIES ? view->edges[i] : view->label;
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(text, CAPTION_LINE_SPACE, 0);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_WRAP);
  }
  apply_style(view);
}

static void apply_style(struct caption_view *view) {
  const int radius = rounded() ? scaled(CAPTION_RADIUS) : 0;
  const uint32_t colour = style.colour == UI_SUBTITLE_YELLOW ? CAPTION_YELLOW : 0xffffff;
  lv_obj_set_style_bg_opa(view->box, box_opacity(), 0);
  lv_obj_set_style_radius(view->box, radius, 0);
  lv_obj_set_style_pad_hor(view->box, boxed() ? scaled(CAPTION_PAD_X) : CAPTION_EDGE_PAD, 0);
  lv_obj_set_style_pad_ver(view->box, boxed() ? scaled(CAPTION_PAD_Y) : CAPTION_EDGE_PAD, 0);
  for (int i = 0; i <= CAPTION_EDGE_COPIES; i++) {
    lv_obj_t *text = i < CAPTION_EDGE_COPIES ? view->edges[i] : view->label;
    lv_obj_set_style_text_font(text, current_font(), 0);
    lv_obj_set_style_max_width(text, view->max_width, 0);
  }
  lv_obj_set_style_text_color(view->label, lv_color_hex(colour), 0);
  for (int i = 0; i < CAPTION_EDGE_COPIES; i++) {
    lv_obj_set_pos(view->edges[i], ui_px(edge_offsets[i][0]), ui_px(edge_offsets[i][1]));
    if (boxed()) lv_obj_add_flag(view->edges[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(view->edges[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void set_caption_text(struct caption_view *view, const char *text) {
  for (int i = 0; i < CAPTION_EDGE_COPIES; i++) lv_label_set_text(view->edges[i], text);
  lv_label_set_text(view->label, text);
}

static int boxed(void) {
  return style.background != UI_SUBTITLE_OUTLINE;
}

static int rounded(void) {
  return style.background == UI_SUBTITLE_ROUNDED_BOX
    || style.background == UI_SUBTITLE_ROUNDED_SEE_THROUGH;
}

static lv_opa_t box_opacity(void) {
  if (!boxed()) return LV_OPA_TRANSP;
  const int opaque = style.background == UI_SUBTITLE_BOX || style.background == UI_SUBTITLE_ROUNDED_BOX;
  return opaque ? LV_OPA_80 : LV_OPA_50;
}

static const lv_font_t *current_font(void) {
  return style.size == UI_SUBTITLE_LARGE ? caption_large_font : caption_font;
}

static void load_caption_fonts(void) {
  if (caption_font) return;
  caption_font = lv_tiny_ttf_create_data(figtree_semibold, figtree_semibold_size,
    CAPTION_FONT_SIZE);
  caption_large_font = lv_tiny_ttf_create_data(figtree_semibold, figtree_semibold_size,
    CAPTION_LARGE_FONT_SIZE);
}

static int scaled(int value) {
  return style.size == UI_SUBTITLE_LARGE ? value * CAPTION_SCALE_PERCENT / 100 : value;
}

static void refresh_preview(void) {
  if (!preview.box) return;
  preview.max_width = PREVIEW_MAX_WIDTH;
  apply_style(&preview);
  set_caption_text(&preview, PREVIEW_TEXT);
  lv_obj_align(preview.box, LV_ALIGN_BOTTOM_MID, 0, -scaled(CAPTION_PAD_Y) * 2);
}

static int audio_shown(void) {
  return choices.count > 1;
}

static int tracks_listed(void) {
  return choices.subtitles_available && tracks.count > 1;
}

static int sheet_offered(void) {
  return audio_shown() || tracks_listed();
}

static int current_focus(void) {
  if (tracks_listed()) return subtitles_on ? 1 + tracks.current : 0;
  return choices.subtitles_available ? 0 : 1 + choices.current;
}

static int subtitles_available(void) {
  return choices.subtitles_available || (subtitles_expected && !stream_reported);
}

static void build_sheet(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  sheet = ui_card(tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sheet, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet, SHEET_GAP, 0);
  lv_obj_align(sheet, LV_ALIGN_BOTTOM_MID, 0, -SCREEN_PAD);
  sheet_title = ui_text(sheet, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_set_style_margin_bottom(sheet_title, ui_px(8), 0);
  lv_obj_set_style_pad_left(sheet_title, ui_px(16), 0);
  sheet_list = lv_obj_create(sheet);
  lv_obj_remove_style_all(sheet_list);
  lv_obj_set_width(sheet_list, SHEET_ROW_WIDTH);
  lv_obj_set_flex_flow(sheet_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet_list, SHEET_GAP, 0);
  lv_obj_set_scroll_dir(sheet_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(sheet_list, LV_SCROLLBAR_MODE_OFF);
  subtitles_heading = build_sheet_heading("Subtitles");
  subtitles_row = build_sheet_row("");
  add_dot(subtitles_row);
  for (int i = 0; i < UI_SUBTITLE_TRACK_LIMIT; i++) {
    subtitle_rows[i] = build_sheet_row("");
    add_dot(subtitle_rows[i]);
  }
  audio_heading = build_sheet_heading("Audio");
  lv_obj_set_style_margin_top(audio_heading, AUDIO_HEADING_SPACE, 0);
  for (int i = 0; i < UI_AUDIO_LIMIT; i++) {
    track_rows[i] = build_sheet_row("");
    add_dot(track_rows[i]);
  }
}

static lv_obj_t *build_sheet_heading(const char *title) {
  lv_obj_t *heading = ui_text(sheet_list, ui_fonts.meta, COLOUR_TEXT_3, title);
  lv_obj_set_style_pad_left(heading, ui_px(16), 0);
  return heading;
}

static void add_dot(lv_obj_t *row) {
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
  lv_obj_align(dot, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_PRIMARY), 0);
}

static lv_obj_t *build_sheet_row(const char *title) {
  lv_obj_t *row = lv_obj_create(sheet_list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, SHEET_ROW_WIDTH, SHEET_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(16), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *name = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, title);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *value = ui_text(row, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_align(value, LV_ALIGN_RIGHT_MID, 0, 0);
  ui_style_row(row, 0);
  return row;
}

static void refresh_caption(void) {
  const int visible = caption_allowed && subtitles_on && choices.subtitles_available &&
    ui_watching() && caption_text[0] && !sheet_open && !ui_help_showing() &&
    !ui_voice_list_showing();
  if (!visible) {
    lv_obj_add_flag(caption.box, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  fit_caption_to_span();
  lv_obj_align(caption.box, LV_ALIGN_BOTTOM_MID, ui_pip_span_shift(1),
    caption_bottom - SCREEN_HEIGHT);
  lv_obj_remove_flag(caption.box, LV_OBJ_FLAG_HIDDEN);
}

static void fit_caption_to_span(void) {
  const int padding = 2 * (boxed() ? scaled(CAPTION_PAD_X) : CAPTION_EDGE_PAD);
  const int width = ui_pip_side(1) ? ui_pip_span_width() - padding : CAPTION_MAX_WIDTH;
  if (width == caption.max_width) return;
  caption.max_width = width;
  apply_style(&caption);
}

static void arrange_caption(const char *text, char *out, size_t size) {
  char rows[CAPTION_ROWS][CAPTION_TEXT];
  const int count = split_rows(text, rows);
  out[0] = 0;
  if (!count) return;
  if (keeps_broadcast_rows(rows, count)) {
    snprintf(out, size, "%s%s%s", rows[0], count > 1 ? "\n" : "", count > 1 ? rows[1] : "");
    return;
  }
  char paragraph[CAPTION_TEXT] = "";
  for (int i = 0; i < count; i++) {
    const size_t used = strlen(paragraph);
    snprintf(paragraph + used, sizeof paragraph - used, "%s%s", used ? " " : "", rows[i]);
  }
  balance(paragraph, out, size);
}

static int split_rows(const char *text, char rows[CAPTION_ROWS][CAPTION_TEXT]) {
  int count = 0;
  const char *row = text;
  while (*row && count < CAPTION_ROWS) {
    const size_t length = strcspn(row, "\n");
    if (length) snprintf(rows[count++], CAPTION_TEXT, "%.*s", (int)length, row);
    row += length + (row[length] == '\n');
  }
  return count;
}

static int keeps_broadcast_rows(char rows[CAPTION_ROWS][CAPTION_TEXT], int count) {
  if (count > 2) return 0;
  for (int i = 0; i < count; i++) {
    if (text_width(rows[i], strlen(rows[i])) > CAPTION_MAX_WIDTH) return 0;
  }
  if (count == 1) return 1;
  if (rows[1][0] == '-') return 1;
  return word_count(rows[0]) > 1 && word_count(rows[1]) > 1;
}

static void balance(const char *paragraph, char *out, size_t size) {
  const size_t length = strlen(paragraph);
  if (text_width(paragraph, length) <= CAPTION_MAX_WIDTH) {
    snprintf(out, size, "%s", paragraph);
    return;
  }
  size_t best = 0;
  int best_width = 0;
  for (size_t at = 1; at < length; at++) {
    if (paragraph[at] != ' ') continue;
    const int left = text_width(paragraph, at);
    const int right = text_width(paragraph + at + 1, length - at - 1);
    const int widest = left > right ? left : right;
    if (best && widest >= best_width) continue;
    best = at;
    best_width = widest;
  }
  if (!best) {
    snprintf(out, size, "%s", paragraph);
    return;
  }
  snprintf(out, size, "%.*s\n%s", (int)best, paragraph, paragraph + best + 1);
}

static int text_width(const char *text, size_t length) {
  char piece[CAPTION_TEXT];
  snprintf(piece, sizeof piece, "%.*s", (int)length, text);
  lv_point_t size;
  lv_text_get_size(&size, piece, current_font(), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x;
}

static int word_count(const char *text) {
  int words = 0;
  int inside = 0;
  for (const char *at = text; *at; at++) {
    const int space = *at == ' ';
    if (!space && !inside) words++;
    inside = !space;
  }
  return words;
}

static int handle_sheet_key(enum ui_key key) {
  if (key == UI_KEY_UP) move_sheet_focus(-1);
  else if (key == UI_KEY_DOWN) move_sheet_focus(1);
  else if (key == UI_KEY_OK) act_on_sheet_row();
  else if (key == UI_KEY_TEXT) toggle_from_key();
  else {
    ui_subtitles_close_sheet();
    const int closing_only = key == UI_KEY_BACK || key == UI_KEY_YELLOW || key == UI_KEY_LEFT ||
      key == UI_KEY_EXIT;
    return closing_only;
  }
  if (!sheet_open) return 1;
  refresh_sheet();
  scroll_to_focus();
  return 1;
}

static void act_on_sheet_row(void) {
  const int subtitle_count = tracks_listed() ? tracks.count : 0;
  if (sheet_focus > subtitle_count) choose_audio(sheet_focus - subtitle_count - 1);
  else if (tracks_listed()) choose_subtitles(sheet_focus - 1);
  else set_subtitles(!subtitles_on);
  if (tracks_listed()) ui_subtitles_close_sheet();
}

static void choose_subtitles(int row) {
  if (subtitles_on != (row >= 0)) set_subtitles(row >= 0);
  if (row < 0 || row == tracks.current) return;
  tracks.current = row;
  if (handlers.choose_subtitles) handlers.choose_subtitles(tracks.ids[row]);
}

static void choose_audio(int track) {
  if (track == choices.current) return;
  choices.current = track;
  if (handlers.choose_audio_track) handlers.choose_audio_track(track);
}

static void move_sheet_focus(int delta) {
  const int first = first_focus();
  sheet_focus = first + ui_step_row(sheet_focus - first, last_focus() - first + 1, delta);
}

static int first_focus(void) {
  return choices.subtitles_available ? 0 : 1;
}

static int last_focus(void) {
  return (tracks_listed() ? tracks.count : 0) + (audio_shown() ? choices.count : 0);
}

static int sheet_list_height(void) {
  const int both = audio_shown() && choices.subtitles_available;
  const int heading = lv_font_get_line_height(ui_fonts.meta) + SHEET_GAP;
  const int above_subtitles = both && tracks_listed() ? heading : 0;
  const int above_audio = both ? heading + AUDIO_HEADING_SPACE : 0;
  const int rows = last_focus() - first_focus() + 1;
  const int whole = rows * SHEET_ROW_PITCH - SHEET_GAP + above_subtitles + above_audio;
  if (whole <= SHEET_LIST_HEIGHT + SHEET_LIST_SLACK) return whole;
  const int top = tracks_listed() ? above_subtitles : above_audio;
  return top + (SHEET_LIST_HEIGHT + SHEET_GAP - top) / SHEET_ROW_PITCH * SHEET_ROW_PITCH - SHEET_GAP;
}

static void refresh_sheet(void) {
  const int listed = tracks_listed();
  const int subtitle_count = listed ? tracks.count : 0;
  lv_label_set_text(sheet_title, ui_subtitles_sheet_title());
  lv_obj_set_height(sheet_list, sheet_list_height());
  show_when(subtitles_heading, listed && audio_shown());
  show_when(subtitles_row, choices.subtitles_available);
  refresh_track_row(subtitles_row, listed ? "Off" : "Subtitles", listed && !subtitles_on,
    sheet_focus == 0);
  lv_label_set_text(lv_obj_get_child(subtitles_row, 1), listed ? "" : subtitles_on ? "On" : "Off");
  for (int i = 0; i < UI_SUBTITLE_TRACK_LIMIT; i++) {
    show_when(subtitle_rows[i], i < subtitle_count);
    if (i >= subtitle_count) continue;
    refresh_track_row(subtitle_rows[i], tracks.labels[i], subtitles_on && i == tracks.current,
      sheet_focus == i + 1);
  }
  show_when(audio_heading, audio_shown() && choices.subtitles_available);
  for (int i = 0; i < UI_AUDIO_LIMIT; i++) {
    const int shown = audio_shown() && i < choices.count;
    show_when(track_rows[i], shown);
    if (!shown) continue;
    refresh_track_row(track_rows[i], choices.labels[i], i == choices.current,
      sheet_focus == subtitle_count + i + 1);
  }
}

static void refresh_track_row(lv_obj_t *row, const char *name, int chosen, int focused) {
  lv_label_set_text(lv_obj_get_child(row, 0), name);
  show_when(lv_obj_get_child(row, 2), chosen);
  ui_style_row(row, focused);
}

static void show_when(lv_obj_t *object, int shown) {
  lv_obj_set_flag(object, LV_OBJ_FLAG_HIDDEN, !shown);
}

static void scroll_to_focus(void) {
  lv_obj_t *row = focused_row();
  const int subtitle_count = tracks_listed() ? tracks.count : 0;
  if (sheet_focus == first_focus()) ui_scroll_to_y(sheet_list, 0);
  else if (sheet_focus == subtitle_count + 1) {
    lv_obj_update_layout(sheet_list);
    ui_scroll_span_into_view(sheet_list, lv_obj_get_y(audio_heading),
      lv_obj_get_y(row) + lv_obj_get_height(row));
  } else ui_scroll_row_into_view(sheet_list, row);
}

static lv_obj_t *focused_row(void) {
  const int subtitle_count = tracks_listed() ? tracks.count : 0;
  if (sheet_focus == 0) return subtitles_row;
  if (sheet_focus <= subtitle_count) return subtitle_rows[sheet_focus - 1];
  return track_rows[sheet_focus - subtitle_count - 1];
}

static void follow_choices(void) {
  if (!sheet_open) return;
  if (!sheet_offered()) ui_subtitles_close_sheet();
  else if (sheet_focus > last_focus()) sheet_focus = current_focus();
  if (sheet_open) refresh_sheet();
}

static const char *no_subtitles_text(void) {
  if (watched_media == UI_MEDIA_FILE) return "No subtitles in this video";
  if (watched_media == UI_MEDIA_RECORDING) return "No subtitles in this recording";
  return "No subtitles on this channel";
}

static void toggle_from_key(void) {
  if (!subtitles_available()) {
    ui_show_message(no_subtitles_text());
    return;
  }
  set_subtitles(!subtitles_on);
  ui_show_message(subtitles_on ? "Subtitles on" : "Subtitles off");
}

static void set_subtitles(int enabled) {
  subtitles_on = enabled != 0;
  if (handlers.set_subtitles) handlers.set_subtitles(subtitles_on);
  refresh_caption();
}
