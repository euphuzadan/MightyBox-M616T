#ifndef FREETVBOX_VOICE_ROWS_H
#define FREETVBOX_VOICE_ROWS_H

#include "voice_rank.h"
#include "voice_results.h"

struct voice_found {
  struct ui_voice_result result;
  struct voice_programme programme;
  struct ui_voice_list_row shown;
};

int voice_rows_find(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);

#endif
