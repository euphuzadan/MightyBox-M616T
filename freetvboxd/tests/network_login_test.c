#define _GNU_SOURCE
#undef NDEBUG
#include <assert.h>
#include "network_library.h"
/* All paths stay inside a private, empty test directory. */
#undef MT_BASE
#undef MT_DIR
#define MT_BASE "."
#define MT_DIR "/cache"
#include "network_library.c"

static const char *list_result;
static const char *fake_list(const struct mt_config *cfg) {
  assert(!strcmp(cfg->password, "test-only"));
  return list_result;
}

int main(void) {
  char root[] = "/tmp/network-login-XXXXXX";
  assert(mkdtemp(root) && !chdir(root) && !mkdir("cache", 0700));
  struct mt_config original = {1, "192.168.0.1", "readonly", "test-only", "Games", ""};
  candidate = original;
  assert(!test_and_save(fake_list));
  assert(!candidate.password[0]);
  struct mt_config saved;
  assert(mt_config_load(&saved) && !saved.password[0]);
  assert(read_config(&saved) && !memcmp(&saved, &original, sizeof saved));
  candidate = original;
  strcpy(candidate.share, "Other");
  list_result = "failed";
  assert(test_and_save(fake_list) && !candidate.password[0]);
  assert(read_config(&saved) && !memcmp(&saved, &original, sizeof saved));
  saved.password[0] = 0;
  strcpy(saved.user, "different");
  assert(!mt_config_save(&saved));
  assert(!close(creat(MT_CACHE ".storage-123abc", 0600)));
  assert(!close(creat(MT_CACHE "server.pem", 0600)));
  assert(mt_config_forget() && mt_config_forget());
  assert(access(CONFIG_FILE, F_OK) && access(MT_CACHE ".storage-123abc", F_OK));
  assert(!unlink(MT_CACHE "server.pem"));
  assert(!rmdir("cache") && !chdir("/") && !rmdir(root));
  puts("Network login checks passed");
  return 0;
}
