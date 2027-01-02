#include <stdlib.h>
#include "own_stream_rules.h"
#include "voice_lists.h"
#include "voice_rank_thread.h"

struct room {
  struct voice_station *stations;
  struct voice_programme *programmes;
  const char **recordings;
  const char **scheduled;
  const char **game_files;
};

static int make_room(struct room *room, const struct voice_sources *sources);
static void free_room(struct room *room);
static int fill_stations(struct voice_station *stations, const struct voice_sources *sources);
static void find_hidden(const struct voice_sources *sources, char *hidden);

int voice_lists_offer(const struct voice_sources *sources) {
  struct room room;
  if (make_room(&room, sources)) {
    free_room(&room);
    return -1;
  }
  struct voice_catalogue_sources offered = {
    .stations = room.stations, .station_count = fill_stations(room.stations, sources),
    .programmes = room.programmes,
    .programme_count = voice_lists_programmes(sources, room.programmes),
    .recordings = room.recordings, .recording_count = sources->recording_count,
    .scheduled = room.scheduled,
    .scheduled_count = sources->series_count + sources->scheduled_count,
    .game_files = room.game_files, .game_file_count = sources->game_file_count,
  };
  for (int i = 0; i < sources->recording_count; i++) {
    room.recordings[i] = sources->recordings[i].title;
  }
  for (int i = 0; i < sources->series_count; i++) room.scheduled[i] = sources->series[i].title;
  for (int i = 0; i < sources->scheduled_count; i++) {
    room.scheduled[sources->series_count + i] = sources->scheduled[i].title;
  }
  for (int i = 0; i < sources->game_file_count; i++) {
    room.game_files[i] = sources->game_files[i].name;
  }
  const int failed = voice_rank_offer(&offered);
  free_room(&room);
  return failed;
}

int voice_lists_programmes(const struct voice_sources *sources,
  struct voice_programme *programmes) {
  const struct ui_guide *guide = sources->guide;
  if (!guide) return 0;
  char hidden[UI_GUIDE_CHANNELS] = {0};
  find_hidden(sources, hidden);
  int count = 0;
  for (int i = 0; i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    if (event->channel < guide->channel_count && hidden[event->channel]) continue;
    programmes[count++] = (struct voice_programme){voice_lists_event_title(guide, event),
      voice_lists_event_channel(guide, event), event->start, event->stop, event->id};
  }
  return count;
}

const char *voice_lists_event_title(const struct ui_guide *guide,
  const struct ui_guide_event *event) {
  return event->title < guide->text_size ? guide->text + event->title : "";
}

int voice_lists_event_channel(const struct ui_guide *guide, const struct ui_guide_event *event) {
  return event->channel < guide->channel_count ? guide->channels[event->channel].number : 0;
}

const struct ui_guide_event *voice_lists_on_now(const struct ui_guide *guide, int channel_number,
  int64_t now) {
  for (int i = 0; guide && i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    if (event->start > now || event->stop <= now) continue;
    if (voice_lists_event_channel(guide, event) == channel_number) return event;
  }
  return NULL;
}

static int make_room(struct room *room, const struct voice_sources *sources) {
  const int events = sources->guide ? sources->guide->event_count : 0;
  const int scheduled = sources->series_count + sources->scheduled_count;
  room->stations = calloc((size_t)sources->channel_count + 1, sizeof *room->stations);
  room->programmes = calloc((size_t)events + 1, sizeof *room->programmes);
  room->recordings = calloc((size_t)sources->recording_count + 1, sizeof *room->recordings);
  room->scheduled = calloc((size_t)scheduled + 1, sizeof *room->scheduled);
  room->game_files = calloc((size_t)sources->game_file_count + 1, sizeof *room->game_files);
  const int complete = room->stations && room->programmes && room->recordings &&
    room->scheduled && room->game_files;
  return complete ? 0 : -1;
}

static void free_room(struct room *room) {
  free(room->stations);
  free(room->programmes);
  free(room->recordings);
  free(room->scheduled);
  free(room->game_files);
}

static int fill_stations(struct voice_station *stations, const struct voice_sources *sources) {
  int count = 0;
  for (int i = 0; i < sources->channel_count; i++) {
    const struct ui_channel *channel = &sources->channels[i];
    if (channel->hidden) continue;
    stations[count++] = (struct voice_station){.number = channel->number, .name = channel->name,
      .radio = channel->radio != 0, .own_stream = own_stream_is_id(channel->uuid),
      .blocked = channel->blocked != 0};
  }
  return count;
}

static void find_hidden(const struct voice_sources *sources, char *hidden) {
  const struct ui_guide *guide = sources->guide;
  for (int i = 0; i < guide->channel_count; i++) {
    for (int j = 0; j < sources->channel_count && !hidden[i]; j++) {
      const struct ui_channel *channel = &sources->channels[j];
      hidden[i] = channel->hidden && channel->number == guide->channels[i].number;
    }
  }
}
