#include "ui_internal.h"
#include "ui_network_rules.h"
#include "fonts.h"

#define ICON_WIDTH ui_px(22)
#define ICON_HEIGHT ui_px(18)
#define BAR_COUNT 4
#define BAR_WIDTH ui_px(4)
#define BAR_GAP ui_px(2)
#define BAR_RADIUS ui_px(1)
#define CLOCK_GAP ui_px(14)
#define BASELINE_LIFT ui_px(2)
#define SOCKET_WIDTH (ICON_WIDTH - 1)
#define SOCKET_LINE ui_px(2)
#define SOCKET_SHOULDER ui_px(5)
#define SOCKET_STEP ui_px(4)
#define CONTACT_COUNT 4
#define CONTACT_WIDTH ui_px(2)
#define CONTACT_GAP ui_px(1)
#define CONTACT_HEIGHT ui_px(4)
#define CONTACT_BOTTOM ui_px(14)
#define ICON_LIT COLOUR_TEXT_2
#define SOCKET_COLOUR COLOUR_TEXT_4
#define ADDRESS_COLOUR COLOUR_TEXT_4
#define ICON_UNLIT COLOUR_SURFACE_3
#define ADDRESS_FONT_PX ui_px(16)
#define ADDRESS_GAP ui_px(10)
#define ADDRESS_DROP 1
#define ADDRESS_FADE_IN_MS 300
#define ADDRESS_HOLD_MS 5000
#define ADDRESS_FADE_OUT_MS 600

static lv_obj_t *icon;
static lv_obj_t *bars[BAR_COUNT];
static lv_obj_t *network_socket;
static lv_obj_t *address;
static lv_font_t *address_font;
static struct ui_network_watch watch;
static int symbol_always = 1;
static int symbol_stays = 1;
static int address_showing;
static lv_opa_t stay_opa = LV_OPA_COVER;

static void build_address(lv_obj_t *parent);
static void follow_connection(const struct ui_network *network);
static void refresh_symbol(void);
static void show_address(const char *text);
static void hide_address(void);
static lv_anim_t fade(lv_obj_t *object, lv_anim_exec_xcb_t set_opa, lv_opa_t from, lv_opa_t to);
static void set_address_opa(void *label, int32_t opa);
static void set_stay_opa(void *symbol, int32_t opa);
static void show_symbol_opa(void);
static void fade_out_after_hold(lv_anim_t *finished);
static void note_address_gone(lv_anim_t *finished);
static void build_bars(void);
static void build_socket(void);
static void socket_line(int x, int y, int width, int height);
static lv_obj_t *block(lv_obj_t *parent, int x, int y, int width, int height, uint32_t colour,
  int radius);
static const int bar_heights[BAR_COUNT] = {6, 10, 14, 18};

lv_obj_t *ui_network_create(lv_obj_t *parent) {
  icon = lv_obj_create(parent);
  lv_obj_remove_style_all(icon);
  lv_obj_set_size(icon, ICON_WIDTH, ICON_HEIGHT);
  lv_obj_remove_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
  build_bars();
  build_socket();
  build_address(parent);
  ui_network_update(NULL, NULL);
  return icon;
}

void ui_network_update(const struct ui_network *network, lv_obj_t *clock) {
  const enum ui_network_kind kind = network ? network->kind : UI_NETWORK_NONE;
  const int lit = kind == UI_NETWORK_WIFI ? network->bars : 0;
  for (int i = 0; i < BAR_COUNT; i++) {
    const uint32_t colour = i < lit ? ICON_LIT : ICON_UNLIT;
    lv_obj_set_style_bg_color(bars[i], lv_color_hex(colour), 0);
    if (kind == UI_NETWORK_ETHERNET) lv_obj_add_flag(bars[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(bars[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (kind == UI_NETWORK_ETHERNET) lv_obj_remove_flag(network_socket, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(network_socket, LV_OBJ_FLAG_HIDDEN);
  if (clock) lv_obj_align_to(icon, clock, LV_ALIGN_OUT_LEFT_MID, -CLOCK_GAP, -BASELINE_LIFT);
  if (network) follow_connection(network);
  lv_obj_align_to(address, icon, LV_ALIGN_OUT_LEFT_BOTTOM, -ADDRESS_GAP,
    address_font->base_line + ADDRESS_DROP);
}

void ui_set_network_symbol_always(int always) {
  symbol_always = always != 0;
  ui_settings_set_network_symbol_always(symbol_always);
  refresh_symbol();
}

lv_obj_t *ui_network_address_label(void) {
  return address;
}

static void build_address(lv_obj_t *parent) {
  address_font = lv_tiny_ttf_create_data(figtree_medium, figtree_medium_size, ADDRESS_FONT_PX);
  address = ui_text(parent, address_font, ADDRESS_COLOUR, "");
  lv_obj_set_style_opa(address, LV_OPA_TRANSP, 0);
}

static void follow_connection(const struct ui_network *network) {
  const int announce = ui_network_follow(&watch, network, lv_tick_get());
  if (announce) show_address(network->address);
  if (watch.lost && address_showing) hide_address();
  refresh_symbol();
}

static void refresh_symbol(void) {
  const int stays = ui_network_symbol_stays(&watch, symbol_always);
  if (stays == symbol_stays) return;
  symbol_stays = stays;
  const lv_opa_t shown = lv_obj_get_style_opa_layered(icon, 0);
  lv_anim_t animation = fade(icon, set_stay_opa, stays ? shown : stay_opa,
    stays ? LV_OPA_COVER : LV_OPA_TRANSP);
  if (!stays && address_showing) lv_anim_set_delay(&animation, ADDRESS_FADE_IN_MS);
  lv_anim_start(&animation);
}

static void show_address(const char *text) {
  address_showing = 1;
  lv_label_set_text(address, text);
  lv_anim_t animation = fade(address, set_address_opa, lv_obj_get_style_opa(address, 0),
    LV_OPA_COVER);
  lv_anim_set_completed_cb(&animation, fade_out_after_hold);
  lv_anim_start(&animation);
}

static void hide_address(void) {
  address_showing = 0;
  lv_anim_t animation = fade(address, set_address_opa, lv_obj_get_style_opa(address, 0),
    LV_OPA_TRANSP);
  lv_anim_start(&animation);
}

static void fade_out_after_hold(lv_anim_t *finished) {
  (void)finished;
  lv_anim_t animation = fade(address, set_address_opa, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_delay(&animation, ADDRESS_HOLD_MS);
  lv_anim_set_completed_cb(&animation, note_address_gone);
  lv_anim_start(&animation);
}

static void note_address_gone(lv_anim_t *finished) {
  (void)finished;
  address_showing = 0;
}

static lv_anim_t fade(lv_obj_t *object, lv_anim_exec_xcb_t set_opa, lv_opa_t from, lv_opa_t to) {
  lv_anim_delete(object, set_opa);
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, object);
  lv_anim_set_values(&animation, from, to);
  lv_anim_set_duration(&animation, to == LV_OPA_COVER ? ADDRESS_FADE_IN_MS : ADDRESS_FADE_OUT_MS);
  lv_anim_set_path_cb(&animation, lv_anim_path_ease_in_out);
  lv_anim_set_exec_cb(&animation, set_opa);
  return animation;
}

static void set_address_opa(void *label, int32_t opa) {
  lv_obj_set_style_opa(label, (lv_opa_t)opa, 0);
  show_symbol_opa();
}

static void set_stay_opa(void *symbol, int32_t opa) {
  (void)symbol;
  stay_opa = (lv_opa_t)opa;
  show_symbol_opa();
}

static void show_symbol_opa(void) {
  const lv_opa_t opa = LV_MAX(stay_opa, lv_obj_get_style_opa(address, 0));
  if (lv_obj_get_style_opa_layered(icon, 0) == opa) return;
  lv_obj_set_style_opa_layered(icon, opa, 0);
}

static void build_bars(void) {
  for (int i = 0; i < BAR_COUNT; i++) {
    const int height = ui_px(bar_heights[i]);
    const int x = i * (BAR_WIDTH + BAR_GAP);
    bars[i] = block(icon, x, ICON_HEIGHT - height, BAR_WIDTH, height, ICON_UNLIT, BAR_RADIUS);
  }
}

static void build_socket(void) {
  network_socket = lv_obj_create(icon);
  lv_obj_remove_style_all(network_socket);
  lv_obj_set_size(network_socket, SOCKET_WIDTH, ICON_HEIGHT);
  lv_obj_align(network_socket, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_remove_flag(network_socket, LV_OBJ_FLAG_SCROLLABLE);
  const int neck_right = SOCKET_WIDTH - SOCKET_SHOULDER;
  socket_line(0, SOCKET_STEP, SOCKET_LINE, ICON_HEIGHT - SOCKET_STEP);
  socket_line(SOCKET_WIDTH - SOCKET_LINE, SOCKET_STEP, SOCKET_LINE, ICON_HEIGHT - SOCKET_STEP);
  socket_line(0, ICON_HEIGHT - SOCKET_LINE, SOCKET_WIDTH, SOCKET_LINE);
  socket_line(0, SOCKET_STEP, SOCKET_SHOULDER + SOCKET_LINE, SOCKET_LINE);
  socket_line(neck_right - SOCKET_LINE, SOCKET_STEP, SOCKET_SHOULDER + SOCKET_LINE, SOCKET_LINE);
  socket_line(SOCKET_SHOULDER, 0, SOCKET_LINE, SOCKET_STEP + SOCKET_LINE);
  socket_line(neck_right - SOCKET_LINE, 0, SOCKET_LINE, SOCKET_STEP + SOCKET_LINE);
  socket_line(SOCKET_SHOULDER, 0, SOCKET_WIDTH - 2 * SOCKET_SHOULDER, SOCKET_LINE);
  const int span = CONTACT_COUNT * CONTACT_WIDTH + (CONTACT_COUNT - 1) * CONTACT_GAP;
  for (int i = 0; i < CONTACT_COUNT; i++) {
    block(network_socket, (SOCKET_WIDTH - span) / 2 + i * (CONTACT_WIDTH + CONTACT_GAP),
      CONTACT_BOTTOM - CONTACT_HEIGHT, CONTACT_WIDTH, CONTACT_HEIGHT, SOCKET_COLOUR, 0);
  }
}

static void socket_line(int x, int y, int width, int height) {
  block(network_socket, x, y, width, height, SOCKET_COLOUR, BAR_RADIUS);
}

static lv_obj_t *block(lv_obj_t *parent, int x, int y, int width, int height, uint32_t colour,
  int radius) {
  lv_obj_t *shape = lv_obj_create(parent);
  lv_obj_remove_style_all(shape);
  lv_obj_set_pos(shape, x, y);
  lv_obj_set_size(shape, width, height);
  lv_obj_set_style_radius(shape, radius, 0);
  lv_obj_set_style_bg_color(shape, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(shape, LV_OPA_COVER, 0);
  lv_obj_remove_flag(shape, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  return shape;
}
