#include <string.h>
#include "stream_identity.h"

#define SYNC 0x47
#define DAMAGED 0x80
#define SECTION_START 0x40
#define HAS_ADAPTATION 0x20
#define PROGRAMME_TABLE 0x00
#define IN_FORCE 0x01
#define SECTION_HEADER 3
#define SECTION_LEAST 12

static int read_stream_id(const uint8_t *packet, uint16_t *id);
static uint16_t id_to_check(uint16_t id);
static void compare(struct stream_identity *identity, uint16_t id);
static uint32_t mpeg_crc32(const uint8_t *data, size_t size);

void stream_identity_start(struct stream_identity *identity) {
  memset(identity, 0, sizeof *identity);
}

void stream_identity_buffer_emptied(struct stream_identity *identity) {
  identity->at = 0;
  identity->foreign_in_a_row = 0;
}

void stream_identity_feed(struct stream_identity *identity, const void *data, size_t size) {
  const uint8_t *bytes = data;
  size_t i = 0;
  while (i < size) {
    if (!identity->at && bytes[i] != SYNC) {
      i++;
      continue;
    }
    const size_t wanted = STREAM_IDENTITY_PACKET - identity->at;
    const size_t step = wanted < size - i ? wanted : size - i;
    memcpy(identity->packet + identity->at, bytes + i, step);
    identity->at += step;
    i += step;
    if (identity->at < STREAM_IDENTITY_PACKET) continue;
    identity->at = 0;
    uint16_t id = 0;
    if (read_stream_id(identity->packet, &id)) compare(identity, id_to_check(id));
  }
}

int stream_identity_report_due(struct stream_identity *identity, int64_t now_ms) {
  if (identity->foreign_in_a_row < STREAM_IDENTITY_FOREIGN_TABLES) return 0;
  const int64_t since_ms = now_ms - identity->reported_ms;
  if (identity->has_reported && since_ms < STREAM_IDENTITY_REPORT_EVERY_MS) return 0;
  identity->has_reported = 1;
  identity->reported_ms = now_ms;
  return 1;
}

static int read_stream_id(const uint8_t *packet, uint16_t *id) {
  const unsigned pid = ((packet[1] & 0x1fu) << 8) | packet[2];
  if (pid || (packet[1] & DAMAGED) || !(packet[1] & SECTION_START)) return 0;
  const size_t pointer_at = 4 + (packet[3] & HAS_ADAPTATION ? 1u + packet[4] : 0u);
  if (pointer_at >= STREAM_IDENTITY_PACKET) return 0;
  const size_t section_at = pointer_at + 1 + packet[pointer_at];
  if (section_at + SECTION_LEAST > STREAM_IDENTITY_PACKET) return 0;
  const uint8_t *section = packet + section_at;
  const size_t size = SECTION_HEADER + (((section[1] & 0x0fu) << 8) | section[2]);
  if (section[0] != PROGRAMME_TABLE || size < SECTION_LEAST) return 0;
  if (section_at + size > STREAM_IDENTITY_PACKET || !(section[5] & IN_FORCE)) return 0;
  if (mpeg_crc32(section, size)) return 0;
  *id = (uint16_t)((section[3] << 8) | section[4]);
  return 1;
}

#ifdef FOREIGN_STREAM_TEST_FILE
#include <stdio.h>
#define TEST_ID_BIT 0x8000u

static uint16_t id_to_check(uint16_t id) {
  unsigned left = 0;
  FILE *file = fopen(FOREIGN_STREAM_TEST_FILE, "r");
  if (!file) return id;
  const int read = fscanf(file, "%u", &left);
  fclose(file);
  if (read < 1 || !left) return id;
  file = fopen(FOREIGN_STREAM_TEST_FILE, "w");
  if (!file) return id;
  fprintf(file, "%u\n", left - 1);
  fclose(file);
  printf("FREETVBOXD FOREIGN STREAM TEST LEFT=%u\n", left - 1);
  return (uint16_t)(id ^ TEST_ID_BIT);
}
#else
static uint16_t id_to_check(uint16_t id) {
  return id;
}
#endif

static void compare(struct stream_identity *identity, uint16_t id) {
  if (!identity->is_known) {
    identity->is_known = 1;
    identity->id = id;
  }
  if (id == identity->id) {
    identity->right_tables++;
    identity->foreign_in_a_row = 0;
    return;
  }
  identity->foreign_id = id;
  identity->foreign_in_a_row++;
  identity->foreign_tables++;
}

static uint32_t mpeg_crc32(const uint8_t *data, size_t size) {
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < size; i++) {
    crc ^= (uint32_t)data[i] << 24;
    for (int bit = 0; bit < 8; bit++) crc = crc & 0x80000000u ? (crc << 1) ^ 0x04c11db7u : crc << 1;
  }
  return crc;
}
