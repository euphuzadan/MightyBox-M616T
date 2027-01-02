#include <string.h>
#include "ui_internal.h"

#define CARD_FILL 0x0b1117
#define CHROME_BLUE 0x4cb8f0
#define BORDER_WIDTH ui_px(2)
#define SCALE_ONE 256
#define FULL_TITLE_PERCENT 80
#define TITLE_LETTER_SPACE ui_px(2)

static const char *const title_words[UI_END_TITLE_COUNT] = {"GAME OVER", "YOU WIN", "ROUND OVER",
  "NEW BEST", "HOLE IN ONE", "EAGLE", "BIRDIE", "PAR", "BOGEY", "WELL PLAYED"};

static lv_image_dsc_t title_images[UI_END_TITLE_COUNT];

static lv_obj_t *title_image(lv_obj_t *parent, const lv_image_dsc_t *image, int scale_percent);

void ui_game_modal_dress(lv_obj_t *card) {
  lv_obj_set_style_radius(card, 0, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(CARD_FILL), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(card, lv_color_hex(CHROME_BLUE), 0);
  lv_obj_set_style_border_width(card, BORDER_WIDTH, 0);
  lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_shadow_width(card, 0, 0);
}

lv_obj_t *ui_game_modal_title(lv_obj_t *parent, enum ui_end_title title, int scale_percent) {
  if (title >= UI_END_TITLE_COUNT) return NULL;
  const lv_image_dsc_t *image = &title_images[title];
  if (!image->data) return ui_game_modal_words(parent, title_words[title], scale_percent);
  return title_image(parent, image, scale_percent);
}

lv_obj_t *ui_game_modal_words(lv_obj_t *parent, const char *words, int scale_percent) {
  const lv_font_t *font = scale_percent >= FULL_TITLE_PERCENT ? ui_fonts.title : ui_fonts.section;
  lv_obj_t *label = ui_text(parent, font, COLOUR_BRAND_YELLOW, words);
  lv_obj_set_style_text_letter_space(label, TITLE_LETTER_SPACE, 0);
  return label;
}

int ui_game_modal_title_is_art(const lv_obj_t *title) {
  return title && lv_obj_check_type(title, &lv_image_class);
}

void ui_game_modal_set_titles(int game, const struct ui_game_cover *titles) {
  ui_game_modal_forget_titles();
  enum ui_end_title kinds[UI_COVER_IMAGES];
  const int count = ui_game_end_titles(game, kinds);
  for (int i = 0; i < count && i < titles->image_count; i++) {
    const struct ui_cover_picture *picture = &titles->images[i];
    ui_describe_argb(&title_images[kinds[i]], picture->pixels, picture->width, picture->height);
  }
}

void ui_game_modal_forget_titles(void) {
  for (int i = 0; i < UI_END_TITLE_COUNT; i++) {
    if (title_images[i].data) lv_image_cache_drop(&title_images[i]);
  }
  memset(title_images, 0, sizeof title_images);
}

static lv_obj_t *title_image(lv_obj_t *parent, const lv_image_dsc_t *image, int scale_percent) {
  lv_obj_t *object = lv_image_create(parent);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_image_set_src(object, image);
  if (scale_percent == 100) return object;
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  lv_obj_set_size(object, width * scale_percent / 100, height * scale_percent / 100);
  lv_image_set_inner_align(object, LV_IMAGE_ALIGN_CENTER);
  lv_image_set_scale(object, (uint32_t)(SCALE_ONE * scale_percent / 100));
  return object;
}
