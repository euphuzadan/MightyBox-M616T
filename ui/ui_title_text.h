#ifndef FREETVBOX_UI_TITLE_TEXT_H
#define FREETVBOX_UI_TITLE_TEXT_H

#include <stddef.h>
#include <stdint.h>

#define UI_TITLE_TEXT_BYTES 64
#define UI_TITLE_FALLBACK_NAME "MightyBox"

int ui_utf8_sequence(const char *text, uint32_t *point);
int ui_utf8_printable(uint32_t point);
int ui_utf8_characters(const char *text);
int ui_title_text_clean(const char *text, char *out, size_t size, int most_characters);
void ui_title_network_name(const char *title, char *out, size_t size);

#endif
