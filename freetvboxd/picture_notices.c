#include <stdio.h>
#include "picture_notices.h"

void picture_notice_offer(struct ui_notice *notice, const char *format_now, const char *sharper,
  int seconds) {
  *notice = (struct ui_notice){
    .kind = UI_NOTICE_PICTURE,
    .title = "Try a sharper picture?",
    .dismiss = "Not now",
    .note = "You can change this later in Settings › Picture and sound › Picture.",
  };
  snprintf(notice->detail, sizeof notice->detail, "The picture is %s now, and your TV lists %s. "
    "If the screen goes black, don't press anything: %s comes back after %d seconds.",
    format_now, sharper, format_now, seconds);
  snprintf(notice->accept, sizeof notice->accept, "Try %s", sharper);
}

void picture_notice_restart(struct ui_notice *notice) {
  *notice = (struct ui_notice){
    .kind = UI_NOTICE_SHARP_MENUS,
    .title = "Restart to make the menus sharper",
    .detail = "It takes about a minute. If you choose Later, the menus get sharper the next time "
      "the box restarts.",
    .accept = "Restart now",
    .dismiss = "Later",
  };
}
