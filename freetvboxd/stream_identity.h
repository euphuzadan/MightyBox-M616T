#ifndef FREETVBOX_STREAM_IDENTITY_H
#define FREETVBOX_STREAM_IDENTITY_H

#include <stddef.h>
#include <stdint.h>

#define STREAM_IDENTITY_PACKET 188
#define STREAM_IDENTITY_FOREIGN_TABLES 3
#define STREAM_IDENTITY_REPORT_EVERY_MS 60000

struct stream_identity {
  uint8_t packet[STREAM_IDENTITY_PACKET];
  size_t at;
  int is_known;
  int is_off;
  unsigned right_tables;
  unsigned foreign_in_a_row;
  unsigned foreign_tables;
  int has_reported;
  int64_t reported_ms;
  uint16_t id;
  uint16_t foreign_id;
};

void stream_identity_start(struct stream_identity *identity);
void stream_identity_buffer_emptied(struct stream_identity *identity);
void stream_identity_feed(struct stream_identity *identity, const void *data, size_t size);
int stream_identity_report_due(struct stream_identity *identity, int64_t now_ms);

#endif
