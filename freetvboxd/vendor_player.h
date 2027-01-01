#ifndef FREETVBOX_VENDOR_PLAYER_H
#define FREETVBOX_VENDOR_PLAYER_H

#include <stdint.h>

#define VENDOR_REFUSED (-200)
#define VENDOR_BUSY (-201)
#define VENDOR_LIBRARY_TEXT 9
#define VENDOR_MODE_OPENING 0
#define VENDOR_MODE_PLAYING 4
#define VENDOR_STOP_LOST_MS 20000
#define VENDOR_STOP_LOST_IN_READ_MS 60000
#define VENDOR_CALL_LOST_MS 60000
#define VENDOR_CALL_LONGEST_MS 600000

#ifndef PLAYER_STUCK_SWITCH
#define PLAYER_STUCK_SWITCH "/tmp/freetvbox-player-stuck"
#endif

#ifndef PLAYER_OTHER_LIBRARY_SWITCH
#define PLAYER_OTHER_LIBRARY_SWITCH "/tmp/freetvbox-other-library"
#endif
#ifndef PLAYER_NO_FEED_SWITCH
#define PLAYER_NO_FEED_SWITCH "/tmp/freetvbox-no-feed"
#endif

int vendor_start(const char *url);
int vendor_start_written(const char *url, const char *path);
int vendor_stop(void);
void vendor_close_source_with(void (*close_source)(void));
int64_t vendor_stop_waited_ms(void);
int vendor_stop_is_lost(int64_t waited_ms, int reading);
int vendor_call_is_lost(int64_t running_ms, int64_t since_last_read_ms);
int vendor_stopped_for_good(void);
int vendor_pause(void);
int vendor_resume(void);
int vendor_seek(int to_ms);
int vendor_speed(int speed);
int vendor_speed_mode(int speed);
int vendor_status(int *mode);
int vendor_play_ended(void);
unsigned vendor_spaced_reads(void);
int vendor_place(uint32_t *milliseconds);
int vendor_total(uint32_t *milliseconds);
int vendor_file_length(uint64_t *bytes);
enum vendor_growth_mode {
  VENDOR_GROWTH_UNKNOWN,
  VENDOR_GROWTH_DIRECT,
  VENDOR_GROWTH_REOPEN_2622
};
enum vendor_growth_mode vendor_library_growth(void);
int vendor_requires_reopen(void);
int vendor_reads_now(void);
int vendor_length_code_known(const unsigned char *code);
void vendor_library_text(char text[VENDOR_LIBRARY_TEXT]);
void vendor_length_code_text(const unsigned char *code, char text[VENDOR_LIBRARY_TEXT]);
int vendor_grow(uint64_t bytes, uint32_t total_ms);
int vendor_feed_from(const char *path);
int vendor_feed_failed(void);
void vendor_feed_end(void);
void vendor_wait_at_the_end(int waits);

#endif
