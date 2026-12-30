#include <string.h>
#include "src/libs/qrcode/qrcodegen.h"
#include "ui_internal.h"

#define BOX_RADIUS ui_px(16)
#define EDGE_ROOM ui_px(32)

static int module_count(const char *link);
static void let_box_pass_parent_edges(lv_obj_t *box);
static int narrower_than_screen(lv_obj_t *object);
static void add_edge_room(lv_event_t *event);

lv_obj_t *ui_qr_create(lv_obj_t *parent) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_style_radius(box, BOX_RADIUS, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  let_box_pass_parent_edges(box);
  lv_obj_t *code = lv_qrcode_create(box);
  lv_qrcode_set_dark_color(code, lv_color_hex(COLOUR_TEXT_1));
  lv_qrcode_set_light_color(code, lv_color_hex(COLOUR_BG));
  return box;
}

int ui_qr_set(lv_obj_t *box, const char *link, const struct ui_qr_size *size) {
  const int modules = module_count(link);
  const int module = LV_MAX(1, size->largest_box / (modules + 2 * size->quiet_modules));
  const int margin = size->quiet_modules * module;
  const int code_size = modules * module;
  lv_obj_t *code = ui_qr_code(box);
  lv_qrcode_set_size(code, code_size);
  lv_qrcode_update(code, link, (uint32_t)strlen(link));
  lv_obj_set_pos(code, margin, margin);
  lv_obj_set_size(box, code_size + 2 * margin, code_size + 2 * margin);
  lv_obj_update_layout(box);
  return margin;
}

lv_obj_t *ui_qr_code(lv_obj_t *box) {
  return lv_obj_get_child(box, 0);
}

static int module_count(const char *link) {
  const int version = qrcodegen_getMinFitVersion(qrcodegen_Ecc_MEDIUM, strlen(link));
  return qrcodegen_version2size(version);
}

static void let_box_pass_parent_edges(lv_obj_t *box) {
  for (lv_obj_t *up = lv_obj_get_parent(box); up && narrower_than_screen(up);
    up = lv_obj_get_parent(up)) {
    if (lv_obj_has_flag(up, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) continue;
    lv_obj_add_flag(up, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(up, add_edge_room, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    lv_obj_refresh_ext_draw_size(up);
  }
}

static int narrower_than_screen(lv_obj_t *object) {
  return lv_obj_get_style_width(object, 0) < SCREEN_WIDTH;
}

static void add_edge_room(lv_event_t *event) {
  lv_event_set_ext_draw_size(event, EDGE_ROOM);
}
