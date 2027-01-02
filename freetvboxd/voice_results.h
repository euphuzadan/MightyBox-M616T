#ifndef FREETVBOX_VOICE_RESULTS_H
#define FREETVBOX_VOICE_RESULTS_H

#include "search_everywhere.h"
#include "voice_intent.h"
#include "voice_lists.h"

struct scheduled_ref {
  int series;
  int index;
};

int voice_results_catalogue(const struct voice_sources *sources,
  struct voice_catalogue *catalogue);
void voice_results_free(struct voice_catalogue *catalogue);
int voice_results_search(const char *query, int games_only,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *results);
void voice_result_channel(const struct voice_channel *channel,
  const struct voice_catalogue *catalogue, struct ui_voice_result *result);
void voice_result_programme(const struct voice_programme *programme,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *result);
void voice_result_recording(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct ui_voice_result *result);
void voice_result_scheduled(const struct scheduled_ref *ref, const struct voice_sources *sources,
  int64_t now, struct ui_voice_result *result);
void voice_result_game_file(const struct ui_game_file *file, struct ui_voice_result *result);
const char *voice_results_channel_name(const struct voice_sources *sources, int number);

#endif
