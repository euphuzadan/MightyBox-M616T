#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ui_internal.h"

#define PAGE_WIDTH ui_px(900)
#define PAGE_GAP ui_px(18)
#define BUTTON_GAP ui_px(16)
#define BUTTON_HEIGHT ui_px(56)
#define BUTTON_WIDTH ui_px(240)
#define CODE_DIGITS 4
#define CODE_TILE ui_px(88)
#define HINT_BOTTOM ui_px(40)
#define BODY_TEXT 600
#define CANCEL_BUTTON 0
#define CONTINUE_BUTTON 1
#define KEEP_BUTTON 0
#define DELETE_BUTTON 1
#define QUESTION_PAGE 0
#define LAST_PAGE 4
#define PAGE_COUNT 5
#define BYTES_PER_GB 1e9
#define KEEP_RECORDINGS_TEXT "To keep recordings, download them first in the web app {address}"

enum view_kind {
  VIEW_HIDDEN,
  VIEW_FACT,
  VIEW_ANSWER,
  VIEW_QUESTION,
  VIEW_CODE,
  VIEW_WAIT,
};

static struct ui_uninstall facts;
static struct ui_uninstall_handlers handlers;
static enum view_kind shown;
static int page;
static int keep;
static int selected;
static int typed;
static char code[CODE_DIGITS + 1];
static char note[UI_UNINSTALL_TEXT];
static lv_obj_t *backdrop;
static lv_obj_t *step_label;
static lv_obj_t *title_label;
static lv_obj_t *body_label;
static lv_obj_t *web_line;
static lv_obj_t *button_row;
static lv_obj_t *buttons[2];
static lv_obj_t *button_labels[2];
static lv_obj_t *code_row;
static lv_obj_t *code_labels[CODE_DIGITS];
static lv_obj_t *typed_labels[CODE_DIGITS];
static lv_obj_t *hint_bar;

static void build_page(void);
static void wrap_to_page(lv_obj_t *label);
static lv_obj_t *build_column(lv_obj_t *parent);
static void build_buttons(lv_obj_t *column);
static void build_code(lv_obj_t *column);
static void show(void);
static void show_stage(void);
static void show_question(void);
static void show_coming_back(void);
static void show_kept(char *body, size_t size);
static void final_delete(char *title, size_t title_size, char *body, size_t body_size);
static void show_deleted(char *body, size_t size);
static void show_code(void);
static void fill(const char *step, const char *title, const char *body, const char *web,
  enum view_kind kind);
static void style_buttons(void);
static void label_buttons(enum view_kind kind);
static void fill_code(void);
static void fill_hints(void);
static void new_code(void);
static int handle_question_key(enum ui_key key);
static int handle_answer_key(enum ui_key key);
static int handle_code_key(enum ui_key key);
static void close_flow(void);
static int digit_of(enum ui_key key);
static void recordings_text(char *out, size_t size);

void ui_set_uninstall_handlers(const struct ui_uninstall_handlers *source) {
  handlers = *source;
}

void ui_uninstall_open(void) {
  page = QUESTION_PAGE;
  keep = 1;
  note[0] = 0;
  if (handlers.open) handlers.open();
}

void ui_set_uninstall(const struct ui_uninstall *source) {
  const enum ui_uninstall_stage before = facts.stage;
  facts = *source;
  if (facts.stage == UI_UNINSTALL_CLOSED) {
    if (backdrop) lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
    shown = VIEW_HIDDEN;
    return;
  }
  if (facts.stage == UI_UNINSTALL_READY && before != UI_UNINSTALL_READY) {
    page = QUESTION_PAGE;
    keep = 1;
  }
  show();
}

int ui_uninstall_showing(void) {
  return shown != VIEW_HIDDEN;
}

void ui_uninstall_close(void) {
  const int underway = facts.stage == UI_UNINSTALL_REQUESTING ||
    facts.stage == UI_UNINSTALL_RESTARTING;
  if (ui_uninstall_showing() && !underway) close_flow();
}

int ui_uninstall_handle_key(enum ui_key key) {
  if (!ui_uninstall_showing()) return 0;
  if (shown == VIEW_WAIT) return 1;
  if (shown == VIEW_CODE) return handle_code_key(key);
  if (shown == VIEW_QUESTION) return handle_question_key(key);
  if (shown == VIEW_ANSWER) return handle_answer_key(key);
  if (key == UI_KEY_OK || key == UI_KEY_BACK || key == UI_KEY_EXIT) close_flow();
  return 1;
}

static void show(void) {
  ui_screensaver_stop();
  if (!backdrop) build_page();
  show_stage();
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
}

static void show_stage(void) {
  switch (facts.stage) {
    case UI_UNINSTALL_READING:
      fill("", "Uninstall MightyBox", "Checking the box.", "", VIEW_WAIT);
      break;
    case UI_UNINSTALL_NEEDS_COMPUTER:
      fill("", "Uninstall from a computer",
        "Use a computer and the recovery instructions saved with this `MightyBox` build. "
        "If you don't have them, stop here.", "", VIEW_FACT);
      break;
    case UI_UNINSTALL_BLOCKED:
      fill("", "Can't uninstall now", facts.message, "", VIEW_FACT);
      break;
    case UI_UNINSTALL_READY:
      show_question();
      break;
    case UI_UNINSTALL_REQUESTING:
      fill("", "Uninstalling MightyBox", "Getting the box ready. Don't unplug the box.", "",
        VIEW_WAIT);
      break;
    case UI_UNINSTALL_REFUSED: {
      char body[BODY_TEXT];
      snprintf(body, sizeof body, "%s MightyBox stays installed.", facts.message);
      fill("", "Uninstall didn't start", body, "", VIEW_FACT);
      break;
    }
    case UI_UNINSTALL_RESTARTING:
      fill("", "Uninstalling MightyBox",
        "The box restarts now. The uninstall takes about 5 minutes. Don't unplug the box. The "
        "Fetch software starts when this is done.", "", VIEW_WAIT);
      break;
    case UI_UNINSTALL_CANCELLED_NOTE: {
      char body[BODY_TEXT];
      snprintf(body, sizeof body, "%s MightyBox stays installed.", facts.message);
      fill("", "Uninstall didn't start", body, "", VIEW_FACT);
      break;
    }
    default:
      break;
  }
}

static void show_question(void) {
  char step[16];
  snprintf(step, sizeof step, "%d of %d", page + 1, PAGE_COUNT);
  char body[BODY_TEXT];
  if (page == QUESTION_PAGE) {
    show_coming_back();
    return;
  }
  if (page == 1 && keep) {
    show_kept(body, sizeof body);
    fill(step, "What is kept", body, "", VIEW_QUESTION);
    return;
  }
  if (page == 1) {
    show_deleted(body, sizeof body);
    fill(step, "What is deleted", body,
      facts.freetvbox_recordings ? KEEP_RECORDINGS_TEXT : "", VIEW_QUESTION);
    return;
  }
  if (page == 2) {
    snprintf(body, sizeof body, "%ld Fetch recording%s go%s back to the Fetch software%s. The "
      "Fetch software starts instead of MightyBox. It may not work: it needs a Fetch "
      "subscription, and a box that Fetch or an internet provider cancelled may stay cancelled.",
      facts.fetch_recordings, facts.fetch_recordings == 1 ? "" : "s",
      facts.fetch_recordings == 1 ? "es" : "",
      facts.set_aside ? ". Recordings that can't go back stay in the Fetch folder" : "");
    fill(step, "What stays on the box", body, "", VIEW_QUESTION);
    return;
  }
  if (page == 3 && keep) {
    fill(step, "Check your backup first", "Recovery is unverified for this MightyBox preview. "
      "Keep a separate backup of your recordings and settings. If you don't have one, "
      "cancel now. The uninstall restarts the box twice.", "", VIEW_QUESTION);
    return;
  }
  if (page == 3) {
    char title[120];
    final_delete(title, sizeof title, body, sizeof body);
    fill(step, title, body, "", VIEW_QUESTION);
    lv_label_set_text(button_labels[CONTINUE_BUTTON], "Delete them");
    return;
  }
  show_code();
}

static void show_coming_back(void) {
  char step[16];
  snprintf(step, sizeof step, "1 of %d", PAGE_COUNT);
  fill(step, "Keep your recordings and settings?", "Keep them if you may use MightyBox again.",
    "", VIEW_ANSWER);
}

static void final_delete(char *title, size_t title_size, char *body, size_t body_size) {
  const long count = facts.freetvbox_recordings + facts.kept_recordings;
  if (count) {
    snprintf(title, title_size, "Delete %ld recording%s and your settings?", count,
      count == 1 ? "" : "s");
  } else {
    snprintf(title, title_size, "Delete your settings?");
  }
  char recordings[120] = "";
  if (facts.freetvbox_recordings) {
    snprintf(recordings, sizeof recordings, "%ld MightyBox recording%s (%.1fGB), ",
      facts.freetvbox_recordings, facts.freetvbox_recordings == 1 ? "" : "s",
      facts.freetvbox_bytes / BYTES_PER_GB);
  }
  char kept[120] = "";
  if (facts.kept_recordings) {
    snprintf(kept, sizeof kept, "%ld kept by an earlier uninstall, ", facts.kept_recordings);
  }
  snprintf(body, body_size, "This deletes %s%syour settings, added games, local and network game saves "
    "and previously kept data. This cannot be undone. The box restarts twice.", recordings, kept);
}

static void show_kept(char *body, size_t size) {
  char recordings[160] = "Your settings stay";
  if (facts.freetvbox_recordings) {
    snprintf(recordings, sizeof recordings, "%ld MightyBox recording%s (%.1fGB) and your "
      "settings stay", facts.freetvbox_recordings, facts.freetvbox_recordings == 1 ? "" : "s",
      facts.freetvbox_bytes / BYTES_PER_GB);
  }
  snprintf(body, size, "%s on the hard drive. Paired phones, the Away from home sign-in, the "
    "Bluetooth remote pairing and developer keys are deleted.%s", recordings,
    facts.kept_recordings ? " Recordings kept by an earlier uninstall stay too." : "");
}

static void show_deleted(char *body, size_t size) {
  char recordings[160];
  recordings_text(recordings, sizeof recordings);
  char kept[120] = "";
  if (facts.kept_recordings) {
    snprintf(kept, sizeof kept, " It also deletes %ld recording%s kept aside by an earlier "
      "uninstall.", facts.kept_recordings, facts.kept_recordings == 1 ? "" : "s");
  }
  snprintf(body, size, "This deletes %s, settings, favourites, the Watchlist, paired phones, "
    "developer keys, saved Wi-Fi details, added games, local and network game saves and "
    "previously kept data.%s", recordings, kept);
}

static void show_code(void) {
  if (!code[0]) new_code();
  char body[BODY_TEXT];
  char step[16];
  snprintf(step, sizeof step, "%d of %d", PAGE_COUNT, PAGE_COUNT);
  snprintf(body, sizeof body, "%sUse the number keys on the remote.", note);
  fill(step, "Type this code to uninstall", body, "", VIEW_CODE);
  fill_code();
}

static void fill(const char *step, const char *title, const char *body, const char *web,
  enum view_kind kind) {
  shown = kind;
  lv_label_set_text(step_label, step);
  ui_set_wrapped_text(title_label, title);
  ui_web_text_set(body_label, body);
  ui_web_text_set(web_line, web);
  if (web[0]) lv_obj_remove_flag(web_line, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(web_line, LV_OBJ_FLAG_HIDDEN);
  if (kind == VIEW_QUESTION || kind == VIEW_FACT || kind == VIEW_ANSWER) {
    lv_obj_remove_flag(button_row, LV_OBJ_FLAG_HIDDEN);
  }
  else lv_obj_add_flag(button_row, LV_OBJ_FLAG_HIDDEN);
  if (kind == VIEW_CODE) lv_obj_remove_flag(code_row, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(code_row, LV_OBJ_FLAG_HIDDEN);
  label_buttons(kind);
  selected = kind == VIEW_ANSWER ? (keep ? KEEP_BUTTON : DELETE_BUTTON) : CANCEL_BUTTON;
  style_buttons();
  fill_hints();
}

static int handle_question_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) {
    close_flow();
    return 1;
  }
  if (key == UI_KEY_LEFT) selected = CANCEL_BUTTON;
  if (key == UI_KEY_RIGHT) selected = CONTINUE_BUTTON;
  style_buttons();
  if (key != UI_KEY_OK) return 1;
  if (selected == CANCEL_BUTTON) {
    close_flow();
    return 1;
  }
  page++;
  if (page == LAST_PAGE) {
    code[0] = 0;
    typed = 0;
    note[0] = 0;
  }
  show_stage();
  return 1;
}

static int handle_answer_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) {
    close_flow();
    return 1;
  }
  if (key == UI_KEY_LEFT) selected = KEEP_BUTTON;
  if (key == UI_KEY_RIGHT) selected = DELETE_BUTTON;
  style_buttons();
  if (key != UI_KEY_OK) return 1;
  keep = selected == KEEP_BUTTON;
  page++;
  show_stage();
  return 1;
}

static int handle_code_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) {
    close_flow();
    return 1;
  }
  const int digit = digit_of(key);
  if (digit < 0 || typed >= CODE_DIGITS) return 1;
  char text[2] = {(char)('0' + digit), 0};
  lv_label_set_text(typed_labels[typed], text);
  if (code[typed] != text[0]) {
    snprintf(note, sizeof note, "That code didn't match, so there's a new one. ");
    new_code();
    show_code();
    return 1;
  }
  typed++;
  if (typed < CODE_DIGITS) return 1;
  code[0] = 0;
  if (handlers.confirm) handlers.confirm(keep);
  return 1;
}

static void close_flow(void) {
  shown = VIEW_HIDDEN;
  page = QUESTION_PAGE;
  keep = 1;
  code[0] = 0;
  if (backdrop) lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  if (handlers.close) handlers.close();
}

static void new_code(void) {
  static int seeded;
  if (!seeded) srand((unsigned)time(NULL) ^ lv_tick_get());
  seeded = 1;
  for (int i = 0; i < CODE_DIGITS; i++) code[i] = (char)('0' + rand() % 10);
  code[CODE_DIGITS] = 0;
  typed = 0;
}

static void fill_code(void) {
  for (int i = 0; i < CODE_DIGITS; i++) {
    const char digit[2] = {code[i], 0};
    lv_label_set_text(code_labels[i], digit);
    lv_label_set_text(typed_labels[i], i < typed ? digit : "");
  }
}

static void fill_hints(void) {
  lv_obj_clean(hint_bar);
  if (shown == VIEW_WAIT) return;
  ui_key_hint(hint_bar, "Back", shown == VIEW_FACT ? "Close" : "Cancel");
}

static void label_buttons(enum view_kind kind) {
  const int answer = kind == VIEW_ANSWER;
  const char *first = kind == VIEW_FACT ? "OK" : "Cancel";
  lv_label_set_text(button_labels[0], answer ? "Keep them" : first);
  lv_label_set_text(button_labels[1], answer ? "Delete them" : "Continue");
  if (kind == VIEW_FACT) lv_obj_add_flag(buttons[CONTINUE_BUTTON], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(buttons[CONTINUE_BUTTON], LV_OBJ_FLAG_HIDDEN);
}

static void style_buttons(void) {
  for (int i = 0; i < 2; i++) {
    const int focused = i == selected;
    lv_obj_set_style_bg_color(buttons[i],
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
    lv_obj_set_style_text_color(button_labels[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
  }
}

static void recordings_text(char *out, size_t size) {
  if (!facts.freetvbox_recordings) {
    snprintf(out, size, "MightyBox");
    return;
  }
  snprintf(out, size, "MightyBox, its %ld recording%s (%.1fGB)", facts.freetvbox_recordings,
    facts.freetvbox_recordings == 1 ? "" : "s", facts.freetvbox_bytes / BYTES_PER_GB);
}

static int digit_of(enum ui_key key) {
  if (key < UI_KEY_DIGIT_0 || key > UI_KEY_DIGIT_9) return -1;
  return (int)(key - UI_KEY_DIGIT_0);
}

static void build_page(void) {
  backdrop = ui_modal_tint(lv_layer_top());
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
  lv_obj_t *column = build_column(backdrop);
  lv_obj_center(column);
  step_label = ui_text(column, ui_fonts.meta, COLOUR_TEXT_3, "");
  title_label = ui_text(column, ui_fonts.display, COLOUR_TEXT_1, "");
  body_label = ui_web_text_create(column, ui_fonts.body, COLOUR_TEXT_2, PAGE_WIDTH);
  wrap_to_page(title_label);
  web_line = ui_web_text_create(column, ui_fonts.body, COLOUR_TEXT_2, PAGE_WIDTH);
  build_code(column);
  build_buttons(column);
  hint_bar = ui_hint_bar(backdrop, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(hint_bar, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -HINT_BOTTOM);
}

static void wrap_to_page(lv_obj_t *label) {
  lv_obj_set_width(label, PAGE_WIDTH);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
}

static lv_obj_t *build_column(lv_obj_t *parent) {
  lv_obj_t *column = lv_obj_create(parent);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, PAGE_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, PAGE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  return column;
}

static void build_buttons(lv_obj_t *column) {
  button_row = lv_obj_create(column);
  lv_obj_remove_style_all(button_row);
  lv_obj_set_size(button_row, PAGE_WIDTH, BUTTON_HEIGHT);
  lv_obj_set_flex_flow(button_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(button_row, BUTTON_GAP, 0);
  lv_obj_set_style_margin_top(button_row, PAGE_GAP, 0);
  lv_obj_remove_flag(button_row, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < 2; i++) {
    buttons[i] = lv_obj_create(button_row);
    lv_obj_remove_style_all(buttons[i]);
    lv_obj_set_size(buttons[i], BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_style_radius(buttons[i], ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(buttons[i], LV_OPA_COVER, 0);
    lv_obj_remove_flag(buttons[i], LV_OBJ_FLAG_SCROLLABLE);
    button_labels[i] = ui_text(buttons[i], ui_fonts.section, COLOUR_TEXT_1,
      i == CANCEL_BUTTON ? "Cancel" : "Continue");
    lv_obj_center(button_labels[i]);
  }
}

static void build_code(lv_obj_t *column) {
  code_row = lv_obj_create(column);
  lv_obj_remove_style_all(code_row);
  lv_obj_set_size(code_row, PAGE_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(code_row, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(code_row, BUTTON_GAP, 0);
  lv_obj_remove_flag(code_row, LV_OBJ_FLAG_SCROLLABLE);
  for (int line = 0; line < 2; line++) {
    lv_obj_t *row = lv_obj_create(code_row);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, CODE_TILE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, BUTTON_GAP, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < CODE_DIGITS; i++) {
      lv_obj_t *tile = ui_card(row, CODE_TILE, CODE_TILE);
      lv_obj_set_style_pad_all(tile, 0, 0);
      lv_obj_t *label = ui_text(tile, ui_fonts.display, line ? COLOUR_TEXT_1 : COLOUR_PRIMARY, "");
      lv_obj_center(label);
      if (line) typed_labels[i] = label;
      else code_labels[i] = label;
    }
  }
}
