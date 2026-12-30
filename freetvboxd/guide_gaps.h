#ifndef FREETVBOX_GUIDE_GAPS_H
#define FREETVBOX_GUIDE_GAPS_H

#include "signal_table.h"
#include "tvh.h"
#include "ui.h"

struct ui_guide_gaps guide_gaps_of(struct signal_channel *channels, int count,
  const struct tvh_guide_channel *listed, const unsigned char *has_programmes, int listed_count);

#endif
