#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "agent_access.h"

#define NOW 1766480000

static char folder[128];
static int failures;

static void test_off_by_default(void);
static void test_add_and_check(void);
static void test_file(void);
static void test_names(void);
static void test_limit(void);
static void test_use_time(void);
static void test_switches(void);
static void test_damaged_files(void);
static void test_remove(void);
static void test_forget(void);
static void fresh_box(void);
static void path_of(const char *name, char *out);
static void read_file(const char *name, char *out, size_t size);
static void write_file(const char *name, const char *text);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(folder, sizeof folder, "/tmp/agent-access-test-%d", (int)getpid());
  test_off_by_default();
  test_add_and_check();
  test_file();
  test_names();
  test_limit();
  test_use_time();
  test_switches();
  test_damaged_files();
  test_remove();
  test_forget();
  fresh_box();
  agent_access_forget_all();
  rmdir(folder);
  if (failures) return 1;
  printf("agent_access_test: ok\n");
  return 0;
}

static void test_off_by_default(void) {
  fresh_box();
  struct agent agent;
  char key[AGENT_KEY_SIZE] = "kept";
  expect(!agent_access_enabled() && !agent_access_delete_allowed(), "both switches are off");
  expect(agent_access_add("Claude Code", NOW, &agent, key) == AGENT_ACCESS_OFF, "no key while off");
  expect(!key[0], "and no key text stays behind");
  expect(agent_access_check("x", NOW, &agent) == AGENT_ACCESS_OFF, "a check says off");
}

static void test_add_and_check(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  struct agent found;
  char key[AGENT_KEY_SIZE];
  char other[AGENT_KEY_SIZE];
  expect(agent_access_add("Claude Code", NOW, &agent, key) == AGENT_ACCESS_OK, "a key is made");
  expect(agent_access_add("Codex", NOW, &found, other) == AGENT_ACCESS_OK, "and a second one");
  expect(!strncmp(key, "ftb_agent_", 10) && strlen(key) == 74 &&
    strspn(key + 10, "0123456789abcdef") == 64, "the key has its prefix and 64 hex digits");
  expect(strcmp(key, other) && strcmp(agent.id, found.id), "two keys differ");
  expect(strlen(agent.id) == 16 && agent.added_at == NOW && !agent.used_at, "id and times");
  expect(agent_access_check(key, NOW, &found) == AGENT_ACCESS_OK &&
    !strcmp(found.id, agent.id) && !strcmp(found.name, "Claude Code"), "the key finds its agent");
  char wrong[AGENT_KEY_SIZE];
  snprintf(wrong, sizeof wrong, "%s", key);
  wrong[73] = wrong[73] == '0' ? '1' : '0';
  expect(agent_access_check(wrong, NOW, &found) == AGENT_ACCESS_UNKNOWN, "one wrong digit fails");
  expect(agent_access_check("", NOW, &found) == AGENT_ACCESS_UNKNOWN, "an empty key fails");
  expect(agent_access_check(agent.id, NOW, &found) == AGENT_ACCESS_UNKNOWN, "an id is no key");
  agent_access_start(folder);
  expect(agent_access_check(key, NOW, &found) == AGENT_ACCESS_OK, "the key works after a restart");
}

static void test_file(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  char text[4096];
  char path[256];
  struct stat facts;
  agent_access_add("Claude Code", NOW, &agent, key);
  read_file("keys", text, sizeof text);
  expect(!strstr(text, key) && !strstr(text, key + 10), "the file does not hold the key");
  expect(strstr(text, "Claude Code") != NULL, "the file holds the name");
  path_of("keys", path);
  expect(!stat(path, &facts) && (facts.st_mode & 0777) == 0600, "the file has mode 600");
  path_of("keys.new", path);
  expect(access(path, F_OK) != 0, "no half-written file stays");
  chmod(folder, 0500);
  char refused[AGENT_KEY_SIZE];
  if (geteuid()) {
    expect(agent_access_add("Codex", NOW, &agent, refused) == AGENT_ACCESS_SAVE_FAILED,
      "a key that is not saved is not given");
    struct agent_access_view view;
    agent_access_view(&view);
    expect(view.count == 1, "and not kept");
  }
  chmod(folder, 0700);
}

static void test_names(void) {
  fresh_box();
  agent_access_set_enabled(1);
  static const char *const refused[] = {"", "   ", "\n", "Freetvbox", "FREE TV BOX", "Fr\303\251etvb0x",
    "MightyBox", "MIGHTY BOX", "MightyBox update", "MightyB\xe2\x80\x8box",
    "The box", "Settings", "Freetvbox update", "\xe2\x80\x8b",
    "\xd0\xa1laude Fr\xd0\xb5\xd0\xb5tvbox", "\xe2\xa0\x80",
    "Ƒreetvbox", "Codex 🎬", "Jose\xcc\x81"};
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
    expect(agent_access_add(refused[i], NOW, &agent, key) == AGENT_ACCESS_BAD_NAME, refused[i]);
  }
  expect(agent_access_add("  Claude:\n Code\xe2\x80\xae  ", NOW, &agent, key) == AGENT_ACCESS_OK &&
    !strcmp(agent.name, "Claude Code"), "a name is cleaned");
  expect(agent_access_add("Ren\xc3\xa9" "e's agent", NOW, &agent, key) == AGENT_ACCESS_OK &&
    !strcmp(agent.name, "Ren\xc3\xa9" "e's agent"), "accents and marks stay");
  expect(agent_access_add("claude code", NOW, &agent, key) == AGENT_ACCESS_NAME_TAKEN &&
    agent_access_add("REN\xc3\x89" "E'S AGENT", NOW, &agent, key) == AGENT_ACCESS_NAME_TAKEN,
    "a name works once, in any capitals");
  agent_access_start(folder);
  struct agent_access_view view;
  agent_access_view(&view);
  expect(view.count == 2 && !strcmp(view.agents[1].name, "Ren\xc3\xa9" "e's agent"),
    "names come back from the file");
}

static void test_limit(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  char longest[UI_AGENT_NAME_BYTES] = "";
  for (int i = 0; i < AGENT_LIMIT; i++) {
    snprintf(longest, sizeof longest, "%02d", i);
    for (int j = 2; j < UI_AGENT_NAME_CHARACTERS; j++) strcat(longest, "\xe1\xbb\x85");
    expect(agent_access_add(longest, NOW, &agent, key) == AGENT_ACCESS_OK, "16 keys fit");
  }
  expect(agent_access_add("one more", NOW, &agent, key) == AGENT_ACCESS_FULL, "the 17th does not");
  agent_access_start(folder);
  struct agent_access_view view;
  agent_access_view(&view);
  expect(view.count == AGENT_LIMIT && !strcmp(view.agents[15].name, longest),
    "16 of the longest names come back");
}

static void test_use_time(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  char before[4096];
  char after[4096];
  agent_access_add("Claude Code", NOW, &agent, key);
  agent_access_check(key, NOW + 10, &agent);
  read_file("keys", before, sizeof before);
  expect(agent.used_at == NOW + 10, "the first use is noted");
  agent_access_check(key, NOW + 69, &agent);
  read_file("keys", after, sizeof after);
  expect(!strcmp(before, after) && agent.used_at == NOW + 10, "no write within a minute");
  agent_access_check(key, NOW + 70, &agent);
  read_file("keys", after, sizeof after);
  expect(strcmp(before, after) && agent.used_at == NOW + 70, "a write after a minute");
  agent_access_check(key, 0, &agent);
  expect(agent.used_at == NOW + 70, "a box with no time notes nothing");
}

static void test_switches(void) {
  fresh_box();
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  expect(agent_access_set_delete(1) && !agent_access_delete_allowed(), "no delete while off");
  agent_access_set_enabled(1);
  agent_access_add("Claude Code", NOW, &agent, key);
  expect(!agent_access_set_delete(1) && agent_access_delete_allowed(), "delete turns on");
  agent_access_start(folder);
  expect(agent_access_enabled() && agent_access_delete_allowed(), "both stay after a restart");
  agent_access_set_enabled(0);
  expect(!agent_access_delete_allowed(), "delete turns off with access");
  expect(agent_access_check(key, NOW, &agent) == AGENT_ACCESS_OFF, "a key is refused while off");
  agent_access_set_enabled(1);
  expect(!agent_access_delete_allowed(), "delete stays off when access comes back");
  expect(agent_access_check(key, NOW, &agent) == AGENT_ACCESS_OK, "the key works again");
}

static void test_damaged_files(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  char whole[4096];
  agent_access_add("Claude Code", NOW, &agent, key);
  agent_access_add("Codex", NOW, &agent, key);
  read_file("keys", whole, sizeof whole);
  const size_t length = strlen(whole);
  for (size_t cut = 0; cut + 1 < length; cut++) {
    char part[4096];
    snprintf(part, sizeof part, "%.*s", (int)cut, whole);
    write_file("keys", part);
    agent_access_start(folder);
    expect(agent_access_check(key, NOW, &agent) == AGENT_ACCESS_UNKNOWN, "a cut file has no keys");
  }
  char broken[4100];
  snprintf(broken, sizeof broken, "%sx\n", whole);
  write_file("keys", broken);
  agent_access_start(folder);
  expect(agent_access_check(key, NOW, &agent) == AGENT_ACCESS_UNKNOWN, "text after the end");
  expect(agent_access_add("Codex", NOW, &agent, key) == AGENT_ACCESS_OK, "a new key repairs it");
  static const char *const switches[] = {"", "access=1", "access=2\ndelete=1\n", "delete=1\n",
    "access=0\ndelete=1\n", "\xff\xfe"};
  for (size_t i = 0; i < sizeof switches / sizeof switches[0]; i++) {
    write_file("access", switches[i]);
    agent_access_start(folder);
    expect(!agent_access_enabled() && !agent_access_delete_allowed(), "a damaged switch is off");
  }
  write_file("access", "access=1\ndelete=9\n");
  agent_access_start(folder);
  expect(agent_access_enabled() && !agent_access_delete_allowed(), "a damaged delete is off");
}

static void test_remove(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agents[3];
  char keys[3][AGENT_KEY_SIZE];
  static const char *const names[] = {"One", "Two", "Three"};
  for (int i = 0; i < 3; i++) agent_access_add(names[i], NOW, &agents[i], keys[i]);
  agent_access_set_enabled(0);
  expect(agent_access_remove(agents[1].id) == AGENT_ACCESS_OK, "a key goes also while off");
  expect(agent_access_remove(agents[1].id) == AGENT_ACCESS_UNKNOWN, "and only once");
  agent_access_set_enabled(1);
  struct agent found;
  expect(agent_access_check(keys[1], NOW, &found) == AGENT_ACCESS_UNKNOWN, "it works no more");
  expect(agent_access_check(keys[0], NOW, &found) == AGENT_ACCESS_OK &&
    agent_access_check(keys[2], NOW, &found) == AGENT_ACCESS_OK, "the others still work");
  struct agent_access_view view;
  agent_access_view(&view);
  expect(view.count == 2 && !strcmp(view.agents[1].name, "Three"), "the order stays");
  expect(agent_access_admits(agents[0].id) == AGENT_ACCESS_OK &&
    agent_access_admits("") == AGENT_ACCESS_OK, "a call with a key, or with no key id, goes on");
  expect(agent_access_admits(agents[1].id) == AGENT_ACCESS_UNKNOWN &&
    agent_access_admits("?") == AGENT_ACCESS_UNKNOWN, "a call of a removed key does not");
  agent_access_set_enabled(0);
  expect(agent_access_admits(agents[0].id) == AGENT_ACCESS_OFF &&
    agent_access_admits("") == AGENT_ACCESS_OFF, "nor any call while off");
}

static void test_forget(void) {
  fresh_box();
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  char path[256];
  agent_access_add("Claude Code", NOW, &agent, key);
  expect(!agent_access_forget_all() && !agent_access_enabled(), "a reset turns it off");
  expect(agent_access_check(key, NOW + 100, &agent) == AGENT_ACCESS_OFF, "and refuses the key");
  path_of("keys", path);
  expect(access(path, F_OK) != 0, "no late write brings the file back");
  agent_access_start(folder);
  agent_access_set_enabled(1);
  expect(agent_access_check(key, NOW, &agent) == AGENT_ACCESS_UNKNOWN, "the keys are gone");
}

static void fresh_box(void) {
  agent_access_start(folder);
  agent_access_forget_all();
  agent_access_start(folder);
}

static void path_of(const char *name, char *out) {
  snprintf(out, 256, "%s/%s", folder, name);
}

static void read_file(const char *name, char *out, size_t size) {
  char path[256];
  path_of(name, path);
  FILE *file = fopen(path, "r");
  out[file ? fread(out, 1, size - 1, file) : 0] = 0;
  if (file) fclose(file);
}

static void write_file(const char *name, const char *text) {
  char path[256];
  path_of(name, path);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL agent access: %s\n", what);
}
