#ifndef FREETVBOX_PICTURE_NOTICES_H
#define FREETVBOX_PICTURE_NOTICES_H

#include "ui.h"

#define MENUS_SHARPER_LATER "The menus get sharper at the next restart"

void picture_notice_offer(struct ui_notice *notice, const char *format_now, const char *sharper,
  int seconds);
void picture_notice_restart(struct ui_notice *notice);

#endif
