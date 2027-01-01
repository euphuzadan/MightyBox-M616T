#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include "maker_library.h"
#include "mosaic_parts.h"
#include "nexus_sizes.h"
#include "pip_log.h"
#include "second_picture.h"
#include "video_capture.h"

typedef int (*set_settings_fn)(void *decoder, const void *settings);

void NEXUS_VideoDecoder_GetDefaultOpenSettings(void *settings);
void *NEXUS_VideoDecoder_Open(unsigned index, const void *settings);
void NEXUS_VideoDecoder_GetSettings(void *decoder, void *settings);
int NEXUS_VideoDecoder_SetSettings(void *decoder, const void *settings);
int NEXUS_VideoDecoder_GetStatus(void *decoder, void *status);
void *NEXUS_VideoDecoder_GetConnector(void *decoder);
void *NEXUS_VideoWindow_Open(void *display, unsigned index);
int NEXUS_VideoWindow_AddInput(void *window, void *input);
int NEXUS_VideoWindow_RemoveInput(void *window, void *input);

#define OPAQUE_BYTES MOSAIC_OPAQUE_BYTES
#define DECODER_SETTINGS_BYTES 216
#define DECODER_ALLOWS_MVC 0xbb
#define DECODER_MAX_WIDTH 0xc8
#define DECODER_MAX_HEIGHT 0xcc
#define SECOND_DECODER 1
#define SECOND_WINDOW 1
#define EXCHANGE_STEPS 4
#define STATUS_WORDS 1024
#define STATUS_PTS 19
#define STATUS_DECODED 29
#define STATUS_DISPLAYED 30
#define STATUS_ERRORS 32

struct window_step {
  void *window;
  void *input;
  int adds;
};

static int is_open;
static int is_exchanged;
static int opened_at_hd;
static unsigned hd_opening;
static int main_stays_hd;
static int main_is_ours;

static int open_second_window(const struct mosaic_place *place);
static int open_second_decoder(void);
static void borrow_main_decoder(const struct mosaic_tile_spec *spec,
  const struct mosaic_place *place);
static int exchange_windows(void);
static void plan_exchange(struct window_step steps[EXCHANGE_STEPS]);
static int run_window_steps(const struct window_step *steps, int count);
static int take_window_step(const struct window_step *change, int undo);
static int give_large_window_back(void);
static void show_in_capture(void);
static int is_known_decoder(void *decoder);
static int reads_hd(void *decoder);
static void limit_to_hd(uint8_t *settings);

int second_picture_main_is_hd(void) {
  return opened_at_hd && hd_opening == mosaic_main_openings() &&
    reads_hd(maker_handle(MAKER_VIDEO_DECODER));
}

int second_picture_open_main_at_hd(void) {
  mosaic_forget_failure();
  opened_at_hd = 0;
  if (!mosaic_check_parents()) return 1;
  if (!is_known_decoder(maker_handle(MAKER_VIDEO_DECODER))) return !mosaic_fail("decoder_settings");
  __atomic_store_n(&main_stays_hd, 1, __ATOMIC_RELEASE);
  const int failed = mosaic_reopen_main_decoder();
  __atomic_store_n(&main_stays_hd, 0, __ATOMIC_RELEASE);
  const int is_hd = !failed && reads_hd(maker_handle(MAKER_VIDEO_DECODER));
  pip_say("MAIN_AT_HD FAILED=%d HD=%d", failed, is_hd);
  if (!is_hd) return !mosaic_fail(failed ? "hd_open" : "hd_refused");
  opened_at_hd = 1;
  hd_opening = mosaic_main_openings();
  return 0;
}

void second_picture_give_main_back(void) {
  if (is_open || !second_picture_main_is_hd()) return;
  opened_at_hd = 0;
  pip_say("MAIN_AT_4K RC=%d", mosaic_reopen_main_decoder());
}

int second_picture_open(const struct mosaic_tile_spec specs[PIP_PICTURES],
  const struct mosaic_place places[PIP_PICTURES]) {
  mosaic_forget_failure();
  if (is_open) return !mosaic_fail("already_open");
  if (!mosaic_check_parents()) return 1;
  if (!second_picture_main_is_hd()) return !mosaic_fail("main_not_hd");
  borrow_main_decoder(&specs[MAKERS_PICTURE], &places[MAKERS_PICTURE]);
  mosaic_put_part(SECOND_PICTURE, &(struct tile){.spec = specs[SECOND_PICTURE]});
  is_open = 1;
  is_exchanged = 0;
  __atomic_store_n(&main_stays_hd, 1, __ATOMIC_RELEASE);
  const int ready = open_second_window(&places[SECOND_PICTURE]) && open_second_decoder() &&
    mosaic_connect_window(SECOND_PICTURE) && mosaic_start_tile(SECOND_PICTURE);
  pip_say("BESIDE OPEN READY=%d AT=%s", ready, mosaic_failed_at());
  if (!ready) {
    second_picture_close();
    return 1;
  }
  show_in_capture();
  return 0;
}

int second_picture_restart(const struct mosaic_tile_spec *spec) {
  mosaic_forget_failure();
  if (!is_open) return !mosaic_fail("not_open");
  video_capture_use_sources(NULL, 0);
  mosaic_stop_tile(SECOND_PICTURE);
  mosaic_part(SECOND_PICTURE)->spec = *spec;
  const int started = mosaic_start_tile(SECOND_PICTURE);
  pip_say("BESIDE RESTART BAND=%u VIDEO=%u STARTED=%d", spec->band, spec->video_pid, started);
  show_in_capture();
  return !started;
}

int second_picture_start_main(const struct mosaic_tile_spec *spec) {
  mosaic_forget_failure();
  if (!is_open) return !mosaic_fail("not_open");
  video_capture_use_sources(NULL, 0);
  if (main_is_ours) mosaic_stop_tile(MAKERS_PICTURE);
  struct tile part = *mosaic_part(MAKERS_PICTURE);
  part.started = 0;
  part.spec = *spec;
  mosaic_put_part(MAKERS_PICTURE, &part);
  main_is_ours = 1;
  const int started = mosaic_start_tile(MAKERS_PICTURE);
  pip_say("BESIDE MAIN BAND=%u VIDEO=%u STARTED=%d", spec->band, spec->video_pid, started);
  show_in_capture();
  return !started;
}

int second_picture_main_is_ours(void) {
  return main_is_ours;
}

uint16_t second_picture_sound_pid(int picture) {
  return mosaic_part(picture)->spec.audio_pid;
}

void second_picture_choose_sound(int picture, uint16_t pid, uint32_t codec) {
  struct tile part = *mosaic_part(picture);
  part.spec.audio_pid = pid;
  part.spec.audio_codec = codec;
  mosaic_put_part(picture, &part);
}

int second_picture_place(const struct mosaic_place places[PIP_PICTURES], int big) {
  mosaic_forget_failure();
  if (!is_open) return !mosaic_fail("not_open");
  const int wants_exchange = big == SECOND_PICTURE;
  if (wants_exchange != is_exchanged && exchange_windows()) return !mosaic_fail("exchange");
  mosaic_part(MAKERS_PICTURE)->rect = places[big].rect;
  const int placed = mosaic_place_window(SECOND_PICTURE, &places[1 - big]);
  show_in_capture();
  return !placed;
}

int second_picture_close(void) {
  if (!is_open) return 0;
  video_capture_use_sources(NULL, 0);
  if (main_is_ours) mosaic_stop_tile(MAKERS_PICTURE);
  main_is_ours = 0;
  const int lost = is_exchanged && give_large_window_back();
  mosaic_close_tile(SECOND_PICTURE);
  mosaic_put_part(MAKERS_PICTURE, &(struct tile){0});
  __atomic_store_n(&main_stays_hd, 0, __ATOMIC_RELEASE);
  is_open = 0;
  pip_say("BESIDE CLOSED LOST_WINDOW=%d", lost);
  return lost;
}

int second_picture_is_open(void) {
  return is_open;
}

void second_picture_log(const char *when) {
  if (!is_open) return;
  uint32_t status[PIP_PICTURES][STATUS_WORDS] = {{0}};
  for (int i = 0; i < PIP_PICTURES; i++) {
    const struct tile *tile = mosaic_part(i);
    if (tile->decoder) NEXUS_VideoDecoder_GetStatus(tile->decoder, status[i]);
  }
  pip_say("BOTH WHEN=%s EXCHANGED=%d MAIN=%u/%u/%u ERRORS=%u SECOND=%u/%u/%u ERRORS=%u", when,
    is_exchanged, status[0][STATUS_DECODED], status[0][STATUS_DISPLAYED], status[0][STATUS_PTS],
    status[0][STATUS_ERRORS], status[1][STATUS_DECODED], status[1][STATUS_DISPLAYED],
    status[1][STATUS_PTS], status[1][STATUS_ERRORS]);
}

int NEXUS_VideoDecoder_SetSettings(void *decoder, const void *settings) {
  static set_settings_fn real_set;
  set_settings_fn set = __atomic_load_n(&real_set, __ATOMIC_ACQUIRE);
  if (!set) {
    *(void **)&set = dlsym(RTLD_NEXT, "NEXUS_VideoDecoder_SetSettings");
    if (!set) return -1;
    __atomic_store_n(&real_set, set, __ATOMIC_RELEASE);
  }
  const int limits = __atomic_load_n(&main_stays_hd, __ATOMIC_ACQUIRE) && settings &&
    is_known_decoder(decoder);
  if (!limits) return set(decoder, settings);
  _Alignas(8) uint8_t limited[DECODER_SETTINGS_BYTES];
  memcpy(limited, settings, sizeof limited);
  if (mosaic_read_word(limited, DECODER_MAX_WIDTH) > PIP_HD_WIDTH) {
    pip_say("CLASS_LIMITED ASKED=%ux%u", mosaic_read_word(limited, DECODER_MAX_WIDTH),
      mosaic_read_word(limited, DECODER_MAX_HEIGHT));
  }
  limit_to_hd(limited);
  return set(decoder, limited);
}

static int open_second_window(const struct mosaic_place *place) {
  struct tile *tile = mosaic_part(SECOND_PICTURE);
  pip_step("OPEN_SECOND_WINDOW");
  tile->window = NEXUS_VideoWindow_Open(maker_handle(MAKER_DISPLAY), SECOND_WINDOW);
  if (!tile->window) return mosaic_fail("second_window");
  return mosaic_place_window(SECOND_PICTURE, place);
}

static int open_second_decoder(void) {
  _Alignas(8) uint8_t settings[OPAQUE_BYTES] = {0};
  NEXUS_VideoDecoder_GetDefaultOpenSettings(settings);
  pip_step("OPEN_SECOND_DECODER");
  struct tile opened = *mosaic_part(SECOND_PICTURE);
  opened.decoder = NEXUS_VideoDecoder_Open(SECOND_DECODER, settings);
  mosaic_put_part(SECOND_PICTURE, &opened);
  if (!opened.decoder) return mosaic_fail("second_decoder");
  if (!is_known_decoder(opened.decoder)) return mosaic_fail("decoder_settings");
  memset(settings, 0, sizeof settings);
  NEXUS_VideoDecoder_GetSettings(opened.decoder, settings);
  limit_to_hd(settings);
  const int rc = NEXUS_VideoDecoder_SetSettings(opened.decoder, settings);
  pip_say("SECOND WINDOW=%p DECODER=%p SETTINGS_RC=%d", opened.window, opened.decoder, rc);
  return rc ? mosaic_fail("second_settings") : 1;
}

static void borrow_main_decoder(const struct mosaic_tile_spec *spec,
  const struct mosaic_place *place) {
  mosaic_put_part(MAKERS_PICTURE, &(struct tile){.spec = *spec, .rect = place->rect,
    .decoder = maker_handle(MAKER_VIDEO_DECODER), .started = 1});
}

static int exchange_windows(void) {
  struct window_step steps[EXCHANGE_STEPS];
  plan_exchange(steps);
  pip_step("EXCHANGE BACK=%d", is_exchanged);
  const int rc = run_window_steps(steps, EXCHANGE_STEPS);
  pip_say("EXCHANGED BACK=%d RC=%d", is_exchanged, rc);
  if (!rc) is_exchanged = !is_exchanged;
  return rc;
}

static void plan_exchange(struct window_step steps[EXCHANGE_STEPS]) {
  void *large = maker_handle(MAKER_WINDOW);
  void *corner = mosaic_part(SECOND_PICTURE)->window;
  void *makers = NEXUS_VideoDecoder_GetConnector(mosaic_part(MAKERS_PICTURE)->decoder);
  void *second = mosaic_part(SECOND_PICTURE)->connector;
  const struct window_step there[EXCHANGE_STEPS] = {
    {large, makers, 0}, {large, second, 1}, {corner, second, 0}, {corner, makers, 1}};
  const struct window_step home[EXCHANGE_STEPS] = {
    {corner, makers, 0}, {corner, second, 1}, {large, second, 0}, {large, makers, 1}};
  memcpy(steps, is_exchanged ? home : there, sizeof there);
}

static int run_window_steps(const struct window_step *steps, int count) {
  for (int i = 0; i < count; i++) {
    const int rc = take_window_step(&steps[i], 0);
    pip_say("WINDOW_STEP N=%d ADDS=%d RC=%d", i + 1, steps[i].adds, rc);
    if (!rc) continue;
    while (i-- > 0) pip_say("WINDOW_STEP UNDONE N=%d RC=%d", i + 1, take_window_step(&steps[i], 1));
    return rc;
  }
  return 0;
}

static int take_window_step(const struct window_step *change, int undo) {
  return change->adds != undo ? NEXUS_VideoWindow_AddInput(change->window, change->input)
    : NEXUS_VideoWindow_RemoveInput(change->window, change->input);
}

static int give_large_window_back(void) {
  struct tile *second = mosaic_part(SECOND_PICTURE);
  void *large = maker_handle(MAKER_WINDOW);
  void *makers = NEXUS_VideoDecoder_GetConnector(mosaic_part(MAKERS_PICTURE)->decoder);
  mosaic_stop_tile(SECOND_PICTURE);
  const struct window_step home[] = {{large, second->connector, 0}, {large, makers, 1},
    {second->window, makers, 0}};
  int lost = 0;
  for (size_t i = 0; i < sizeof home / sizeof home[0]; i++) {
    const int rc = take_window_step(&home[i], 0);
    pip_say("WINDOW_HOME N=%zu RC=%d", i + 1, rc);
    lost |= rc != 0;
  }
  second->input_added = 0;
  is_exchanged = 0;
  return lost;
}

static void show_in_capture(void) {
  const struct tile *makers = mosaic_part(MAKERS_PICTURE);
  const struct tile *second = mosaic_part(SECOND_PICTURE);
  void *large = is_exchanged ? second->decoder : makers->decoder;
  void *corner = is_exchanged ? makers->decoder : second->decoder;
  const struct video_capture_source sources[PIP_PICTURES] = {
    {large, makers->rect.x, makers->rect.y, makers->rect.width, makers->rect.height},
    {corner, second->rect.x, second->rect.y, second->rect.width, second->rect.height},
  };
  video_capture_use_sources(sources, PIP_PICTURES);
}

static int is_known_decoder(void *decoder) {
  return decoder &&
    nexus_size_bytes(NEXUS_SIZE_VIDEO_DECODER, decoder) == DECODER_SETTINGS_BYTES;
}

static int reads_hd(void *decoder) {
  _Alignas(8) uint8_t settings[OPAQUE_BYTES] = {0};
  if (!is_known_decoder(decoder)) return 0;
  NEXUS_VideoDecoder_GetSettings(decoder, settings);
  return mosaic_read_word(settings, DECODER_MAX_WIDTH) == PIP_HD_WIDTH &&
    mosaic_read_word(settings, DECODER_MAX_HEIGHT) == PIP_HD_HEIGHT &&
    !settings[DECODER_ALLOWS_MVC];
}

static void limit_to_hd(uint8_t *settings) {
  mosaic_put_word(settings, DECODER_MAX_WIDTH, PIP_HD_WIDTH);
  mosaic_put_word(settings, DECODER_MAX_HEIGHT, PIP_HD_HEIGHT);
  settings[DECODER_ALLOWS_MVC] = 0;
}
