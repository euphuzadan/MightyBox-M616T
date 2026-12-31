#pragma once
#include "ui.h"
#define MT_BASE "/tmp/sda1/freetvbox/alpine"
#define MT_DIR "/var/lib/mighty-games"
#define MT_CACHE MT_BASE MT_DIR "/"
#define MT_LIMIT 10000
struct mt_entry { char name[96],id[65]; int system; unsigned bytes; int detected; };
extern struct mt_entry *mt_list;
extern int mt_count,mt_busy,mt_ready;
extern const char *mt_status;
void mt_request(int index);
int mt_collect(void);
int mt_check(void);
void ui_mt_tick(void);
struct mt_config {
  int smb;
  char ip[32], user[96], password[128], share[96], folder[256];
};
int mt_config_load(struct mt_config *out);
/* Starts a list request. mt_collect reports success only after saving. */
int mt_config_save(const struct mt_config *cfg);
int mt_config_forget(void);
