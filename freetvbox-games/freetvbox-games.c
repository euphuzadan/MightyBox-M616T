#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
static int scrubbing, quiet_game, half_volume;
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <time.h>
#include <unistd.h>
#include "game_files.h"
#include "game_place.h"
#include "game_shared.h"
#include "sound_ring.h"
#include "sound_decimator.h"
#include "game_cores.h"
#include "board_play.h"

#define PAUSED_SLEEP_MS 20
static struct {
  unsigned frames, late, rebased, max_late_us;
} pacing;

static void report_pacing(void) {
  printf("GAME PACING FRAMES=%u LATE=%u REBASED=%u MAX_LATE_US=%u\n",
    pacing.frames, pacing.late, pacing.rebased, pacing.max_late_us);
}
#define NANOSECONDS 1000000000LL
#define SOUND_BLOCK_FRAMES 1024u

struct runner_options {
  const char *game;
  const char *system;
  const char *saves;
  const char *shared;
};

extern char **environ;

static volatile sig_atomic_t stop_requested;
static struct sound_ring *audio_ring;
static unsigned mapped_keys(unsigned keys,unsigned flags);
static int check_audio(void);
static int mega_audio;
// +9 dB at normal levels, soft knee above 24000 and bounded below full scale.
static int md_level(int value) {
  int a = ((value < 0 ? -value : value) * 2886 + 512) / 1024;
  if (a > 24000) {
    int excess = a - 24000;
    a = 24000 + (int)((int64_t)8000 * excess / (8000 + excess));
  }
  return value < 0 ? -a : a;
}
static struct sound_decimator decimator;

static void write_decimated(const int16_t *stereo_frames, size_t count);
static int parse_runner_options(int argc, char **argv, struct runner_options *options);
static int play_board(int argc, char **argv);
static struct game_shared *map_shared(const char *path);
static uint8_t *read_whole(const char *path, size_t *size);
static uint8_t *read_game(const struct game_system_info *info, const char *path, size_t *size);
static void publish_shape(const struct game_core *core, struct game_shared *shared);
static long long frame_step_ns(const struct game_core *core);
static uint8_t *read_game(const struct game_system_info *info, const char *path, size_t *size) {
  if (!info || info->loads_from_path) return NULL;
  return read_whole(path, size);
}

static void publish_shape(const struct game_core *core, struct game_shared *shared) {
  shared->core_mhz = core->frame_millihertz();
  struct game_frame_shape shape;
  core->frame_shape(&shape);
  shared->width = shape.width;
  shared->height = shape.height;
  shared->pixel_width = shape.pixel_width;
  shared->pixel_height = shape.pixel_height;
}

static int write_whole(const char *path, const uint8_t *data, size_t size);
static void run_loop(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static int handle_command(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static void save_place(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static int store_place(const struct game_core *core, const struct runner_options *options);
static void restore_place(const struct game_core *core, const struct runner_options *options);
static void save_battery(const struct game_core *core, const struct runner_options *options);
static void restore_battery(const struct game_core *core, const struct runner_options *options);
static void save_path(const struct runner_options *options, const char *suffix, char *out,
  size_t size);
static void on_stop(int signal_number);
static void stop_with_parent(void);
static void wait_for(const struct timespec *deadline);
static void sleep_until(struct timespec *deadline, long long step_ns);
static void sleep_ms(int ms);

int main(int argc, char **argv) {
  if (argc==2 && !strcmp(argv[1],"--check-audio")) return check_audio();
  if (argc==2 && !strcmp(argv[1],"--check-players")) {
    if (game_check_players()) return 1;
    puts("Independent emulator inputs OK");
    return 0;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  if (argc >= 5 && !strcmp(argv[1], "--play-board")) return play_board(argc, argv);
  game_cores_construct(argc, argv, environ);
  struct runner_options options;
  if (parse_runner_options(argc, argv, &options)) {
    fprintf(stderr, "usage: freetvbox-games --play-game <file> --system <flag> --saves <dir> "
      "--shared <file>\n");
    return 64;
  }
  stop_with_parent();
  signal(SIGTERM, on_stop);
  signal(SIGINT, on_stop);
  struct game_shared *shared = map_shared(options.shared);
  if (!shared) return 2;
  audio_ring = &shared->audio;
  const struct game_core *core = game_core_for(options.system);
  const struct game_system_info *info = game_system_info(game_system_from_flag(options.system));
  size_t size = 0;
  mega_audio = info && info->system == GAME_SYSTEM_MEGA_DRIVE;
  uint8_t *game = read_game(info, options.game, &size);
  const int loaded = core && info && (game || info->loads_from_path) &&
    size <= (size_t)info->bytes_limit && !core->load(options.game, game, size, shared->pixels);
  printf("GAMES RUNNER LOAD FILE=%s SYSTEM=%s BYTES=%zu LOADED=%d\n", options.game, options.system,
    size, loaded);
  if (!loaded) {
    shared->state = GAME_STATE_FAILED;
    free(game);
    return 3;
  }
  restore_battery(core, &options);
  restore_place(core, &options);
  publish_shape(core, shared);
  shared->state = GAME_STATE_RUNNING;
  run_loop(core, shared, &options);
  report_pacing();
  save_battery(core, &options);
  save_place(core, shared, &options);
  shared->state = GAME_STATE_ENDED;
  core->unload();
  free(game);
  return 0;
}

static int check_audio(void) {
  static struct sound_ring ring;
  audio_ring=&ring;
  int16_t frames[400];
  for (int i=0;i<200;i++) { frames[i*2]=12000; frames[i*2+1]=-3000; }
  game_audio_set_rate(223721);
  game_audio_write(frames,3);
  game_audio_write(frames+6,197);
  if (sound_ring_rate(&ring)!=55930 || ring.written!=50 ||
      abs(ring.samples[98]-12000)>2 || ring.samples[99]!=-3000) return 1;
  game_audio_set_rate(44100);
  game_audio_write(frames,200);
  if (ring.written!=250 || sound_ring_rate(&ring)!=44100 || ring.samples[499]!=-3000) return 2;
  mega_audio=1;
  game_audio_set_rate(223721);
  game_audio_write(frames,200);
  if (ring.samples[598] < 24000 || ring.samples[598] >= 32000 ||
      ring.samples[599] != -8455 || md_level(0)!=0) return 3;
  for (int i=1;i<=32768;i++) {
    if (md_level(i)<md_level(i-1) || md_level(i)>=32000 || md_level(-i)!=-md_level(i)) return 4;
  }
  half_volume=1;
  game_audio_write(frames,200);
  if (ring.samples[699]!=-4227) return 5;
  game_audio_set_rate(44100);
  game_audio_write(frames,200);
  if (ring.samples[1099]!=-1500) return 6;
  quiet_game=1;
  game_audio_write(frames,200);
  if (ring.written!=550) return 7;
  if (mapped_keys(GAME_BUTTON_A|GAME_BUTTON_START,8)!=(GAME_BUTTON_B|GAME_BUTTON_START) ||
    mapped_keys(GAME_BUTTON_B,0)!=GAME_BUTTON_B || mapped_keys(GAME_BUTTON_B,8)!=GAME_BUTTON_A) return 8;
  printf("Audio levels and A/B swap OK. Notice offset %u\n",(unsigned)__builtin_offsetof(struct game_shared,quick_notice));
  puts("Mega Drive gain +9 dB and peak limiting OK");
  puts("Stereo conversion, split batches and normal-rate passthrough OK");
  return 0;
}

void game_audio_set_rate(uint32_t frames_per_second) {
  if (audio_ring) audio_ring->rate = sound_decimator_set_rate(&decimator, frames_per_second);
}

void game_audio_write(const int16_t *stereo_frames, size_t count) {
  if (scrubbing || quiet_game || !audio_ring || !stereo_frames) return;
  if (decimator.factor > 1 || half_volume) {
    write_decimated(stereo_frames, count);
    return;
  }
  const uint32_t limited = count < SOUND_RING_FRAMES ? (uint32_t)count : SOUND_RING_FRAMES;
  sound_ring_write(audio_ring, stereo_frames, limited);
}

static void write_decimated(const int16_t *stereo_frames, size_t count) {
  int16_t fewer[SOUND_BLOCK_FRAMES * SOUND_RING_CHANNELS];
  while (count > 0) {
    const uint32_t block = count < SOUND_BLOCK_FRAMES ? (uint32_t)count : SOUND_BLOCK_FRAMES;
    uint32_t made = block;
    if (decimator.factor > 1)
      made = sound_decimator_run(&decimator, stereo_frames, block, fewer);
    else
      memcpy(fewer, stereo_frames, block * SOUND_RING_CHANNELS * sizeof(*fewer));
    for (uint32_t i = 0; i < made * SOUND_RING_CHANNELS; i++) {
      if (mega_audio && decimator.factor > 1) fewer[i] = md_level(fewer[i]);
      if (half_volume) fewer[i] /= 2;
    }
    sound_ring_write(audio_ring, fewer, made);
    stereo_frames += block * SOUND_RING_CHANNELS;
    count -= block;
  }
}

static int parse_runner_options(int argc, char **argv, struct runner_options *options) {
  memset(options, 0, sizeof *options);
  if (argc < 3 || strcmp(argv[1], "--play-game")) return 1;
  options->game = argv[2];
  for (int i = 3; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--system")) options->system = argv[i + 1];
    else if (!strcmp(argv[i], "--saves")) options->saves = argv[i + 1];
    else if (!strcmp(argv[i], "--shared")) options->shared = argv[i + 1];
    else return 1;
  }
  return !options->system || !options->saves || !options->shared;
}

static int play_board(int argc, char **argv) {
  const int with_art = argc == 7 && !strcmp(argv[5], "--art");
  if ((argc != 5 && !with_art) || strcmp(argv[3], "--shared")) return 64;
  stop_with_parent();
  signal(SIGTERM, on_stop);
  signal(SIGINT, on_stop);
  struct game_shared *shared = map_shared(argv[4]);
  if (!shared) return 2;
  return board_play(argv[2], with_art ? argv[6] : NULL, shared, &stop_requested);
}

static struct game_shared *map_shared(const char *path) {
  const int fd = open(path, O_RDWR);
  if (fd < 0) return NULL;
  const off_t size = lseek(fd, 0, SEEK_END);
  if (size < 0 || (size_t)size < sizeof(struct game_shared)) {
    close(fd);
    return NULL;
  }
  void *memory = mmap(NULL, sizeof(struct game_shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (memory == MAP_FAILED) return NULL;
  struct game_shared *shared = memory;
  return shared->magic == GAME_SHARED_MAGIC ? shared : NULL;
}

static uint8_t *read_whole(const char *path, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long length = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t *data = length > 0 ? malloc((size_t)length) : NULL;
  const int complete = data && fread(data, 1, (size_t)length, file) == (size_t)length;
  fclose(file);
  if (!complete) {
    free(data);
    return NULL;
  }
  *size = (size_t)length;
  return data;
}

static int write_whole(const char *path, const uint8_t *data, size_t size) {
  char temporary[GAME_PATH_LIMIT * 2 + 8];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int wrote = fwrite(data, 1, size, file) == size && !fflush(file) &&
    !fsync(fileno(file));
  const int closed = fclose(file) == 0;
  if (!wrote || !closed) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path);
}

/* Snapshots never touch the automatic resume file. One runner per game. */
struct history {
  size_t bytes;
  unsigned capacity, count, next, ticks;
  uint8_t *data;
};
static struct history past;
static unsigned mapped_keys(unsigned keys,unsigned flags) {
  if (!(flags&8)) return keys;
  return (keys&~(GAME_BUTTON_A|GAME_BUTTON_B)) |
    ((keys&GAME_BUTTON_A)?GAME_BUTTON_B:0) | ((keys&GAME_BUTTON_B)?GAME_BUTTON_A:0);
}
static void clear_history(void) {
  past.next = past.count = past.ticks = 0;
}
static void capture_history(const struct game_core *core) {
  if (++past.ticks < 12) return;
  past.ticks = 0;
  size_t size = core->state_size();
  if (!size || size > 8u*1024*1024) return;
  if (size != past.bytes) {
    free(past.data);
    clear_history();
    past.bytes = size;
    past.capacity = (96u*1024*1024)/size;
    if (past.capacity > 150) past.capacity = 150;
    past.data = malloc(size*past.capacity);
  }
  if (!past.data) return;
  if (core->save_state(past.data + past.next*size, size)) {
    clear_history();
    return;
  }
  past.next = (past.next+1)%past.capacity;
  if (past.count < past.capacity) past.count++;
}
static int rewind_step(const struct game_core *core) {
  if (!past.count || past.bytes != core->state_size()) return 0;
  past.next = (past.next + past.capacity-1)%past.capacity;
  if (core->load_state(past.data+past.next*past.bytes,past.bytes)) {
    clear_history();
    return 0;
  }
  past.count--;
  return 1;
}
#define CHEAT_API(prefix) extern void prefix##_retro_cheat_reset(void); \
  extern void prefix##_retro_cheat_set(unsigned, _Bool, const char *)
CHEAT_API(clownmdemu);
CHEAT_API(fceumm);
CHEAT_API(mgba);
CHEAT_API(pcsx);
static void cheat_poll(struct game_shared *s,const struct runner_options *o) {
  static unsigned seen;
  unsigned seq=s->cheat_seq;
  if (seq==seen || (seq&1)) return;
  __sync_synchronize();
  char packed[16*17];
  for(unsigned i=0;i<sizeof packed;i++)packed[i]=s->cheat_code[i];
  unsigned mask=s->cheat_mask;
  __sync_synchronize();
  if (seq!=s->cheat_seq) return;
  seen=seq;
  void (*apply)(unsigned,_Bool,const char*)=NULL;
  unsigned count=0;
  for(int slot=0;slot<16 && count<16;slot++){
  char *digits=packed+slot*17,code[24];
  digits[16]=0;
  if(slot && !*digits)continue;
  size_t n=strlen(digits);
  int hex=strspn(digits,"0123456789ABCDEF")==n;
  code[0]=0;
  if (!strcmp(o->system,"md")) {
    if(n==9 && digits[4]=='-' && strspn(digits,"ABCDEFGHJKLMNPRSTVWXYZ0123456789-")==9 &&
       !strchr(digits+5,'-') && strchr(digits,'-')==digits+4) strcpy(code,digits);
    if(slot==0){clownmdemu_retro_cheat_reset(); apply=clownmdemu_retro_cheat_set;}
    if (hex && n==8) snprintf(code,sizeof code,"FF%.4s:%.4s",digits,digits+4);
  } else if (!strcmp(o->system,"nes")) {
    if(slot==0){fceumm_retro_cheat_reset(); apply=fceumm_retro_cheat_set;}
    if ((n==6||n==8) && strspn(digits,"APZLGITYEOXUKSVN")==n) strcpy(code,digits);
  } else if (!strcmp(o->system,"gba")) {
    if(slot==0){mgba_retro_cheat_reset(); apply=mgba_retro_cheat_set;}
    if (hex && (n==16 || n==12)) snprintf(code,sizeof code,"%.8s %.8s",digits,digits+8);
  } else if (!strcmp(o->system,"ps1")) {
    if(slot==0){pcsx_retro_cheat_reset(); apply=pcsx_retro_cheat_set;}
    if (hex && n==12 && (!strncmp(digits,"80",2)||!strncmp(digits,"30",2)))
      snprintf(code,sizeof code,"%.8s %.4s",digits,digits+8);
  } else return;
  if((mask&8) && code[0])apply(count++,1,code);
  }
  clear_history();
  printf("GAME CHEATS system=%s submitted=%u\n",o->system,count);
}


static int quick_slot(const struct game_core *core, const struct runner_options *options,
    unsigned action) {
  char path[GAME_PATH_LIMIT*2];
  const size_t size = core->state_size();
  if (!size || size > 16u*1024*1024) return 1;
  save_path(options,action<=2 ? "slot1" : "slot2",path,sizeof path);
  if (action & 1) {
    uint8_t *state = malloc(size);
    if (!state) return 1;
    int failed = core->save_state(state,size) || write_whole(path,state,size);
    free(state);
    return failed;
  }
  struct stat st;
  if (stat(path,&st) || st.st_size != (off_t)size) return 1;
  size_t n=0;
  uint8_t *state = read_whole(path,&n);
  int failed = !state || n!=size || core->load_state(state,n);
  free(state);
  if (!failed) clear_history();
  return failed;
}
static void notice(struct game_shared *shared,unsigned code) {
  shared->quick_notice = ((shared->quick_notice+256)&~255u)|code;
  printf("GAME SHORTCUT %u\n",code);
}

static void run_loop(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {
  unsigned last = 0;

  struct timespec deadline;
  clock_gettime(CLOCK_MONOTONIC, &deadline);
  while (!stop_requested) {
    if (handle_command(core, shared, options)) return;
    cheat_poll(shared,options);
    unsigned flags=shared->menu_flags;
    quiet_game=(flags&6)!=0;
    half_volume=flags&16;
    if ((flags&1) && past.count) clear_history();
    unsigned request=shared->menu_action;
    if (request && request<=4) {
      shared->menu_action=0;
      int failed=quick_slot(core,options,request);
      notice(shared,failed ? ((request&1)?5:6) : request);
    }
    if (shared->state == GAME_STATE_PAUSED) {
      sleep_ms(PAUSED_SLEEP_MS);
      clock_gettime(CLOCK_MONOTONIC, &deadline);
      continue;
    }
    unsigned input=shared->buttons[0], action=0;
    if (input&(1u<<21)) {
      for (unsigned i=1;i<=4;i++) if (input&(1u<<(21+i))) action=i;
    } else if (input&(1u<<20)) action=8;
    if (action && action<=4 && !last) {
      int failed = quick_slot(core,options,action);
      notice(shared,failed ? ((action&1)?5:6) : action);
    }
    scrubbing = action==8 && !(flags&1);
    if (scrubbing && !rewind_step(core)) {
      if (last!=9) notice(shared,7);
      last=9;
      sleep_ms(40);
      clock_gettime(CLOCK_MONOTONIC,&deadline);
      continue;
    }
    last=action;
    if (!scrubbing && !(flags&1)) capture_history(core);
    core->set_buttons(scrubbing ? 0 : mapped_keys(input&0x3fff,flags),
      scrubbing ? 0 : mapped_keys(shared->buttons[1],flags));
    shared->frame_serial++;
    __sync_synchronize();
    core->run_frame();
    publish_shape(core, shared);
    __sync_synchronize();
    shared->frame_serial++;
    shared->frames_run++;
    sleep_until(&deadline, scrubbing ? 65000000LL : frame_step_ns(core)/((flags&2)?2:1));
  }
}

static long long frame_step_ns(const struct game_core *core) {
  const uint32_t millihertz = core->frame_millihertz();
  return NANOSECONDS * 1000LL / (millihertz ? millihertz : 60000);
}

static int handle_command(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {
  const uint32_t serial = shared->command_serial;
  if (serial == shared->handled_serial) return 0;
  const enum game_command command = (enum game_command)shared->command;
  shared->handled_serial = serial;
  if (command == GAME_COMMAND_QUIT) return 1;
  if (command == GAME_COMMAND_PAUSE && shared->state != GAME_STATE_PAUSED) {
    shared->state = GAME_STATE_PAUSED;
    save_battery(core, options);
    save_place(core, shared, options);
  }
  if (command == GAME_COMMAND_RUN) shared->state = GAME_STATE_RUNNING;
  if (command == GAME_COMMAND_RESTART) {
    clear_history();
    core->reset();
    shared->state = GAME_STATE_RUNNING;
  }
  return 0;
}

static void save_place(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {
  game_place_note(shared, store_place(core, options));
}

static int store_place(const struct game_core *core, const struct runner_options *options) {
  const size_t size = core->state_size();
  uint8_t *state = size ? malloc(size) : NULL;
  if (!state) {
    printf("GAMES RUNNER SAVE PLACE BYTES=%zu FAILED=1\n", size);
    return 1;
  }
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "state", path, sizeof path);
  const int failed = core->save_state(state, size) || write_whole(path, state, size);
  printf("GAMES RUNNER SAVE PLACE BYTES=%zu FAILED=%d\n", size, failed);
  free(state);
  return failed;
}

static void restore_place(const struct game_core *core, const struct runner_options *options) {
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "state", path, sizeof path);
  size_t size = 0;
  uint8_t *state = read_whole(path, &size);
  if (!state) return;
  const int failed = core->load_state(state, size);
  printf("GAMES RUNNER RESTORE PLACE BYTES=%zu FAILED=%d\n", size, failed);
  free(state);
}

static void save_battery(const struct game_core *core, const struct runner_options *options) {
  size_t size = 0;
  const uint8_t *battery = core->battery(&size);
  if (!battery || !size) return;
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "sav", path, sizeof path);
  write_whole(path, battery, size);
}

static void restore_battery(const struct game_core *core, const struct runner_options *options) {
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "sav", path, sizeof path);
  size_t size = 0;
  uint8_t *battery = read_whole(path, &size);
  if (!battery) return;
  core->restore_battery(battery, size);
  free(battery);
}

static void save_path(const struct runner_options *options, const char *suffix, char *out,
  size_t size) {
  game_file_save_path(options->game, options->saves, suffix, out, size);
}

static void on_stop(int signal_number) {
  (void)signal_number;
  stop_requested = 1;
}

static void sleep_until(struct timespec *deadline, long long step_ns) {
  long long next = (long long)deadline->tv_nsec + step_ns;
  deadline->tv_sec += (time_t)(next / NANOSECONDS);
  deadline->tv_nsec = (long)(next % NANOSECONDS);
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const long long late = ((long long)now.tv_sec - deadline->tv_sec) * NANOSECONDS +
    (now.tv_nsec - deadline->tv_nsec);
  pacing.frames++;
  if (late > 0) {
    pacing.late++;
    if (late / 1000 > pacing.max_late_us) pacing.max_late_us = (unsigned)(late / 1000);
    /* Keep normal jitter on the original clock. Bound catch-up after a long
       stall to half a frame of debt, without skipping emulation steps. */
    if (late >= step_ns) {
      pacing.rebased++;
      *deadline = now;
      deadline->tv_nsec -= (long)(step_ns / 2);
      if (deadline->tv_nsec < 0) {
        deadline->tv_sec--;
        deadline->tv_nsec += NANOSECONDS;
      }
    }
    return;
  }
  wait_for(deadline);
}

static void sleep_ms(int ms) {
  usleep((useconds_t)ms * 1000);
}

static void stop_with_parent(void) {
#ifdef __linux__
  prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
}

static void wait_for(const struct timespec *deadline) {
#ifdef __linux__
  while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, deadline, NULL) == EINTR) {
    if (stop_requested) return;
  }
#else
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const long long left = ((long long)deadline->tv_sec - now.tv_sec) * NANOSECONDS +
    (deadline->tv_nsec - now.tv_nsec);
  if (left <= 0) return;
  const struct timespec pause = {(time_t)(left / NANOSECONDS), (long)(left % NANOSECONDS)};
  nanosleep(&pause, NULL);
#endif
}
