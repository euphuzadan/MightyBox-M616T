#include <stdio.h>
#include <unistd.h>
#include "stream_identity.h"
#include "stream_packets.h"

#define TEN 1538
#ifdef FOREIGN_STREAM_TEST_FILE
#define IN_TEST_BUILD 1
#else
#define IN_TEST_BUILD 0
#endif

static struct stream_identity identity;
static int failures;

static void choose(const char *text);
static unsigned foreign_after(unsigned tables);
static void expect(int condition, const char *what);

int main(void) {
  unlink(SWITCH_FILE);
  stream_identity_start(&identity);
  expect(!foreign_after(5), "no file: a right stream stays right");
  choose("3");
  const unsigned foreign = foreign_after(3);
  const int has_line = stream_identity_report_due(&identity, 0);
  expect(foreign == (IN_TEST_BUILD ? 3 : 0), "three tables are foreign in a test build only");
  expect(has_line == IN_TEST_BUILD, "and only a test build has a line for them");
  stream_identity_buffer_emptied(&identity);
  expect(!foreign_after(2), "the tables after them are right again");
  unlink(SWITCH_FILE);
  if (failures) return 1;
  printf("STREAM IDENTITY SWITCH TEST OK, %s\n", IN_TEST_BUILD ? "test build" : "release build");
  return 0;
}

static void choose(const char *text) {
  FILE *file = fopen(SWITCH_FILE, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static unsigned foreign_after(unsigned tables) {
  uint8_t table[PACKET_BYTES];
  put_programme_table(table, TEN, 1, 256);
  for (unsigned i = 0; i < tables; i++) stream_identity_feed(&identity, table, sizeof table);
  return identity.foreign_in_a_row;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
