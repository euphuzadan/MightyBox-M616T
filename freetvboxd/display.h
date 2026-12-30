#ifndef FREETVBOX_DISPLAY_H
#define FREETVBOX_DISPLAY_H

#include <stddef.h>
#include "agent_api.h"
#include "box_requests.h"
#include "nexus_spike_plan.h"
#include "ui.h"

typedef void (*display_read_tuners_fn)(struct ui_tuner *tuners, int count);

int display_board_init(void);
int display_hdcp_disabled(void);
int display_start(const char *version, display_read_tuners_fn read_tuners);
#define DISPLAY_PRIVATE_PAGE 4
int display_send_screenshot(int fd);
int display_send_shared_screenshot(int fd);
int display_send_video_screenshot(int fd);
int display_send_agent_screen(int fd, const struct agent_screen_copy *copy);
int display_set_overlay_mode(const char *mode);
int display_standing_by(void);
int display_install_holding(void);
int display_welcome_page_showing(void);
int display_ui_alive(void);
const char *display_ui_loop_state(void);
void display_note_hardware_ready(void);
void display_request_wake(void);
void display_set_game_hold_cover(int covers_silence);
void display_request_tv_off_standby(void);
void display_request_tv_wake(void);
int display_idle_seconds(void);
int display_plays(void);
void display_note_use(void);
void display_set_standby_after(int minutes);
void display_parental_changed(void);
void display_set_channel_hidden(const char *uuid, int hidden);
void display_request_intro(void);
void display_request_kids_intro(int animation);
void display_request_still_there_times(const struct ui_still_there_times *times);
void display_run_blit_experiment(const struct spike_state *state, char *out, size_t size);
void display_refresh_schedule(void);
enum box_request_outcome display_run_request(enum box_request_kind kind, const void *input,
  void *output, int *result);

#endif
