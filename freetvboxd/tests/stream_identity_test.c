#include <stdio.h>
#include "stream_identity.h"
#include "stream_packets.h"

#define TEN 1538
#define ABC 545

static struct stream_identity identity;
static uint8_t packet[PACKET_BYTES];
static int failures;

static int feed(unsigned stream, unsigned tables, int64_t now_ms);
static unsigned foreign_after(void);
static void expect(int condition, const char *what);

int main(void) {
  stream_identity_start(&identity);
  expect(!feed(TEN, 1, 0), "the first table names the stream");
  expect(!feed(ABC, 2, 0), "two foreign tables have no line");
  expect(identity.id == TEN && identity.foreign_id == ABC, "both ids are kept for the log");
  feed(TEN, 1, 0);
  expect(!feed(ABC, 2, 0), "a right table starts the count again");
  expect(feed(ABC, 1, 0), "the third in a row has a line");
  expect(!feed(ABC, 200, 59999), "no second line within a minute");
  expect(feed(ABC, 1, 60000), "and the next one after a minute");
  feed(TEN, 1, 130000);
  expect(!feed(ABC, 2, 130000), "two foreign tables have no line later either");

  put_programme_table(packet, ABC, 1, 256);
  packet[9] ^= 1;
  expect(!foreign_after(), "a table with a bit error says nothing");
  put_programme_table(packet, ABC, 1, 256);
  packet[1] |= 0x80;
  expect(!foreign_after(), "a damaged packet says nothing");
  put_programme_table(packet, ABC, 1, 256);
  packet[2] = 0x11;
  expect(!foreign_after(), "another table says nothing");

  put_programme_table(packet, ABC, 1, 256);
  feed(TEN, 1, 0);
  put_programme_table(packet, ABC, 1, 256);
  stream_identity_feed(&identity, packet, 100);
  stream_identity_feed(&identity, packet + 100, 88);
  expect(identity.foreign_in_a_row == 1, "a packet in two parts is read");
  if (failures) return 1;
  printf("STREAM IDENTITY TEST OK\n");
  return 0;
}

static int feed(unsigned stream, unsigned tables, int64_t now_ms) {
  uint8_t table[PACKET_BYTES];
  put_programme_table(table, stream, 1, 256);
  for (unsigned i = 0; i < tables; i++) stream_identity_feed(&identity, table, sizeof table);
  return stream_identity_report_due(&identity, now_ms);
}

static unsigned foreign_after(void) {
  stream_identity_start(&identity);
  feed(TEN, 1, 0);
  stream_identity_feed(&identity, packet, sizeof packet);
  return identity.foreign_in_a_row;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
