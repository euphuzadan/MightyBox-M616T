#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_mcp.h"
#include "ui_settings_rows.h"

#define TEXT_WIDTH ui_px(706)
#define TEXT_X ui_px(4)
#define LEAD_Y ui_px(72)
#define ADDRESS_NAME_Y (ui_settings_row_y(2) + ui_px(2))
#define ADDRESS_Y (ADDRESS_NAME_Y + ui_px(28))
#define MORE_ROWS_Y ui_settings_row_y(3)
#define ADD_KEYS_Y (ui_settings_row_y(5) + ui_px(8))
#define KEY_ROWS_Y ui_settings_row_y(1)
#define NO_KEYS_NOTE_Y (KEY_ROWS_Y + ui_px(38))
#define REFERENCE_NAME_Y ui_px(154)
#define REFERENCE_Y ui_px(186)
#define GUIDE_NAME_Y ui_px(240)
#define GUIDE_Y ui_px(272)
#define ADD_KEYS_TEXT "Add keys in the web app"
#define NO_ADDRESS_TEXT "Connect Freetvbox to your home network to see its address"
#define DATE_TEXT 32

enum server_row { ROW_OFF, ROW_ON, ROW_KEYS, ROW_DELETE, SERVER_ROWS };

static const char *const off_on[2] = {"Off", "On"};
static const char off_text[] = "Lets AI apps on your computer, such as Claude, search the guide, "
  "record and play things on the TV. They can't change parental controls or see a PIN.";
static const char delete_text[] = "On: AI apps can move a recording to Deleted, where you can "
  "restore it. They can't delete it for good, or delete a protected one.";
static const char api_text[] = "Lets your own programs and scripts use the box. Each one is paired "
  "once, like a phone.";

static struct ui_mcp mcp;
static struct ui_mcp_handlers handlers;
static char box_address[UI_TEXT];
static char key_to_remove[UI_MCP_KEY_ID];
static lv_obj_t *server_rows[SERVER_ROWS];
static lv_obj_t *more_list;
static lv_obj_t *off_note;
static lv_obj_t *address_name;
static lv_obj_t *address_label;
static lv_obj_t *add_keys_note;
static lv_obj_t *key_list;
static lv_obj_t *key_rows[UI_MCP_KEY_LIMIT];
static lv_obj_t *no_keys_text;
static lv_obj_t *no_keys_note;
static lv_obj_t *remove_text;
static lv_obj_t *remove_list;
static lv_obj_t *remove_rows[2];
static lv_obj_t *delete_rows[2];
static lv_obj_t *reference_name;
static lv_obj_t *reference_label;

static void build_server_page(lv_obj_t *page);
static void build_keys_page(lv_obj_t *page);
static void build_remove_page(lv_obj_t *page);
static void build_delete_page(lv_obj_t *page);
static void build_api_page(lv_obj_t *page);
static lv_obj_t *build_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour, int y);
static lv_obj_t *build_add_keys_note(lv_obj_t *page, int y);
static void show_addresses(void);
static void show_link(lv_obj_t *name, const char *name_text, lv_obj_t *link, const char *ending);
static void refresh_server(int focused_row);
static void refresh_keys(int focused_row);
static void set_hidden(lv_obj_t *object, int hidden);
static int same_day(int64_t one, int64_t other);

void ui_set_mcp_handlers(const struct ui_mcp_handlers *wanted) {
  handlers = *wanted;
}

void ui_mcp_create(lv_obj_t *const pages[UI_MCP_PAGES]) {
  build_server_page(pages[UI_MCP_PAGE_SERVER]);
  build_keys_page(pages[UI_MCP_PAGE_KEYS]);
  build_remove_page(pages[UI_MCP_PAGE_REMOVE]);
  build_delete_page(pages[UI_MCP_PAGE_DELETE]);
  build_api_page(pages[UI_MCP_PAGE_HTTP_API]);
  show_addresses();
}

void ui_mcp_take(const struct ui_mcp *fresh) {
  mcp = *fresh;
}

void ui_mcp_set_address(const char *address) {
  snprintf(box_address, sizeof box_address, "%s", address);
  show_addresses();
}

int ui_mcp_on(void) {
  return mcp.enabled;
}

int ui_mcp_rows(enum ui_mcp_page page) {
  if (page == UI_MCP_PAGE_HTTP_API) return 0;
  if (page == UI_MCP_PAGE_KEYS) return mcp.count;
  return page == UI_MCP_PAGE_SERVER && mcp.enabled ? SERVER_ROWS : 2;
}

int ui_mcp_first_row(enum ui_mcp_page page) {
  if (page == UI_MCP_PAGE_SERVER) return mcp.enabled ? ROW_ON : ROW_OFF;
  return page == UI_MCP_PAGE_DELETE ? mcp.delete_allowed : 0;
}

enum ui_mcp_next ui_mcp_choose(enum ui_mcp_page page, int row) {
  if (page == UI_MCP_PAGE_SERVER && row == ROW_KEYS) return UI_MCP_OPEN_KEYS;
  if (page == UI_MCP_PAGE_SERVER && row == ROW_DELETE) return UI_MCP_OPEN_DELETE;
  if (page == UI_MCP_PAGE_SERVER) {
    mcp.enabled = row == ROW_ON;
    if (!mcp.enabled) mcp.delete_allowed = 0;
    if (handlers.set_enabled) handlers.set_enabled(mcp.enabled);
  }
  if (page == UI_MCP_PAGE_DELETE) {
    mcp.delete_allowed = row == ROW_ON;
    if (handlers.set_delete) handlers.set_delete(mcp.delete_allowed);
  }
  if (page == UI_MCP_PAGE_REMOVE && row == 1 && handlers.remove_key) {
    handlers.remove_key(key_to_remove);
  }
  return page == UI_MCP_PAGE_DELETE || page == UI_MCP_PAGE_REMOVE ? UI_MCP_CLOSE : UI_MCP_STAY;
}

int ui_mcp_ask_to_remove(int row) {
  if (row < 0 || row >= mcp.count) return 0;
  char text[UI_AGENT_NAME_BYTES + UI_LONG_TEXT];
  snprintf(key_to_remove, sizeof key_to_remove, "%s", mcp.keys[row].id);
  snprintf(text, sizeof text, "%s can no longer use the box. To add it again, make a new key in "
    "the web app.", mcp.keys[row].name);
  ui_settings_question_ask(remove_text, remove_list, text);
  return 1;
}

void ui_mcp_refresh(enum ui_mcp_page page, int focused_row) {
  if (page == UI_MCP_PAGE_SERVER) refresh_server(focused_row);
  if (page == UI_MCP_PAGE_KEYS) refresh_keys(focused_row);
  for (int i = 0; page == UI_MCP_PAGE_DELETE && i < 2; i++) {
    ui_settings_row_mark_chosen(delete_rows[i], mcp.delete_allowed == i);
    ui_settings_row_focus(delete_rows[i], focused_row == i);
  }
  if (page != UI_MCP_PAGE_REMOVE) return;
  for (int i = 0; i < 2; i++) ui_settings_row_focus(remove_rows[i], focused_row == i);
  if (focused_row == 1) return;
  lv_obj_set_style_text_color(lv_obj_get_child(remove_rows[1], 0), lv_color_hex(COLOUR_RECORD), 0);
}

const char *ui_mcp_summary(void) {
  return off_on[mcp.enabled != 0];
}

const char *ui_mcp_developer_summary(int ssh_on) {
  if (ssh_on && mcp.enabled) return "SSH and MCP on";
  return ssh_on ? "SSH on" : mcp.enabled ? "MCP on" : "Off";
}

void ui_mcp_key_detail(const struct ui_mcp_key_times *times, char *out, size_t size) {
  char used[UI_TEXT] = "Never used";
  char added[DATE_TEXT + 16] = "";
  char date[DATE_TEXT];
  char at[DATE_TEXT];
  const time_t used_at = (time_t)times->used_at;
  const time_t added_at = (time_t)times->added_at;
  if (used_at) {
    strftime(date, sizeof date, "%-d %b %Y", localtime(&used_at));
    ui_guide_format_time(times->used_at, times->clock_24_hour, 0, at, sizeof at);
    if (same_day(times->used_at, times->now)) snprintf(used, sizeof used, "Last used today, %s", at);
    else snprintf(used, sizeof used, "Last used %s", date);
  }
  if (added_at) {
    strftime(date, sizeof date, "%-d %b %Y", localtime(&added_at));
    snprintf(added, sizeof added, " \xc2\xb7 Added %s", date);
  }
  snprintf(out, size, "%s%s", used, added);
}

static void build_server_page(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, 2);
  for (int i = 0; i < 2; i++) server_rows[i] = ui_settings_choice_create(list, off_on[i]);
  off_note = build_text(page, ui_fonts.body, COLOUR_TEXT_2, ADDRESS_NAME_Y);
  ui_set_wrapped_text(off_note, off_text);
  address_name = build_text(page, ui_fonts.body, COLOUR_TEXT_2, ADDRESS_NAME_Y);
  address_label = build_text(page, ui_fonts.section, COLOUR_TEXT_1, ADDRESS_Y);
  more_list = ui_settings_list(page, 2);
  lv_obj_set_y(more_list, MORE_ROWS_Y);
  server_rows[ROW_KEYS] = ui_settings_row_create(more_list, "Keys");
  server_rows[ROW_DELETE] = ui_settings_row_create(more_list, "Delete recordings");
  add_keys_note = build_add_keys_note(page, ADD_KEYS_Y);
}

static void build_keys_page(lv_obj_t *page) {
  lv_obj_t *lead = build_text(page, ui_fonts.body, COLOUR_TEXT_2, LEAD_Y);
  ui_set_wrapped_text(lead, "Each app has its own key.");
  key_list = ui_settings_list(page, UI_MCP_KEYS_SHOWN);
  lv_obj_set_y(key_list, KEY_ROWS_Y);
  for (int i = 0; i < UI_MCP_KEY_LIMIT; i++) key_rows[i] = ui_settings_noted_row_create(key_list);
  no_keys_text = build_text(page, ui_fonts.body, COLOUR_TEXT_3, KEY_ROWS_Y);
  ui_set_wrapped_text(no_keys_text, "No keys yet");
  no_keys_note = build_add_keys_note(page, NO_KEYS_NOTE_Y);
}

static void build_remove_page(lv_obj_t *page) {
  remove_text = ui_settings_question_create(page);
  remove_list = ui_settings_question_list(page, remove_text);
  remove_rows[0] = ui_settings_row_create(remove_list, "Cancel");
  remove_rows[1] = ui_settings_row_create(remove_list, "Remove");
}

static void build_delete_page(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, 2);
  for (int i = 0; i < 2; i++) delete_rows[i] = ui_settings_choice_create(list, off_on[i]);
  ui_set_wrapped_text(ui_settings_note_create(page, 2), delete_text);
}

static void build_api_page(lv_obj_t *page) {
  lv_obj_t *lead = build_text(page, ui_fonts.body, COLOUR_TEXT_2, LEAD_Y);
  ui_set_wrapped_text(lead, api_text);
  reference_name = build_text(page, ui_fonts.body, COLOUR_TEXT_2, REFERENCE_NAME_Y);
  reference_label = build_text(page, ui_fonts.section, COLOUR_TEXT_1, REFERENCE_Y);
  lv_obj_t *guide = build_text(page, ui_fonts.body, COLOUR_TEXT_2, GUIDE_NAME_Y);
  ui_set_wrapped_text(guide, "Guide with examples:");
  lv_obj_t *guide_link = build_text(page, ui_fonts.section, COLOUR_TEXT_1, GUIDE_Y);
  lv_label_set_text(guide_link, "furey.github.io/freetvbox/http-api");
}

static lv_obj_t *build_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour, int y) {
  lv_obj_t *label = ui_text(page, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, TEXT_WIDTH);
  lv_obj_set_pos(label, TEXT_X, y);
  return label;
}

static lv_obj_t *build_add_keys_note(lv_obj_t *page, int y) {
  lv_obj_t *note = ui_web_text_create(page, ui_fonts.body, COLOUR_TEXT_2, TEXT_WIDTH);
  lv_obj_set_pos(note, TEXT_X, y);
  return note;
}

static void show_addresses(void) {
  if (!add_keys_note) return;
  char text[UI_LONG_TEXT];
  if (box_address[0]) snprintf(text, sizeof text, ADD_KEYS_TEXT ": `%s`", box_address);
  else snprintf(text, sizeof text, ADD_KEYS_TEXT ".");
  ui_web_text_set(add_keys_note, text);
  ui_web_text_set(no_keys_note, text);
  show_link(address_name, "Address:", address_label, "/mcp");
  show_link(reference_name, "Reference, on this box:", reference_label, "/api");
}

static void show_link(lv_obj_t *name, const char *name_text, lv_obj_t *link, const char *ending) {
  char text[UI_LONG_TEXT] = "";
  if (box_address[0]) snprintf(text, sizeof text, "http://%s%s", box_address, ending);
  ui_set_wrapped_text(name, box_address[0] ? name_text : NO_ADDRESS_TEXT);
  lv_label_set_text(link, text);
}

static void refresh_server(int focused_row) {
  char keys[DATE_TEXT];
  snprintf(keys, sizeof keys, "%d", mcp.count);
  ui_settings_row_set_value(server_rows[ROW_KEYS], mcp.count ? keys : "None");
  ui_settings_row_set_value(server_rows[ROW_DELETE], off_on[mcp.delete_allowed != 0]);
  for (int i = 0; i < SERVER_ROWS; i++) {
    if (i < ROW_KEYS) ui_settings_row_mark_chosen(server_rows[i], mcp.enabled == i);
    ui_settings_row_focus(server_rows[i], focused_row == i);
  }
  set_hidden(off_note, mcp.enabled);
  lv_obj_t *const shown_when_on[] = {address_name, address_label, more_list, add_keys_note};
  for (int i = 0; i < 4; i++) set_hidden(shown_when_on[i], !mcp.enabled);
}

static void refresh_keys(int focused_row) {
  for (int i = 0; i < UI_MCP_KEY_LIMIT; i++) {
    set_hidden(key_rows[i], i >= mcp.count);
    if (i >= mcp.count) continue;
    ui_settings_noted_row_set(key_rows[i], mcp.keys[i].name, mcp.keys[i].detail);
    ui_settings_row_focus(key_rows[i], focused_row == i);
  }
  set_hidden(no_keys_text, mcp.count > 0);
  set_hidden(no_keys_note, mcp.count > 0);
  if (focused_row >= 0 && focused_row < mcp.count) {
    ui_settings_show_row(key_list, key_rows[focused_row]);
  }
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static int same_day(int64_t one, int64_t other) {
  const time_t first = (time_t)one;
  const time_t second = (time_t)other;
  struct tm first_day;
  struct tm second_day;
  localtime_r(&first, &first_day);
  localtime_r(&second, &second_day);
  return first_day.tm_year == second_day.tm_year && first_day.tm_yday == second_day.tm_yday;
}
