#ifndef FREETVBOX_STREAM_PACKETS_H
#define FREETVBOX_STREAM_PACKETS_H

#include <stdint.h>
#include <string.h>

#define PACKET_BYTES 188

static uint32_t crc_of(const uint8_t *data, size_t size) {
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < size; i++) {
    crc ^= (uint32_t)data[i] << 24;
    for (int bit = 0; bit < 8; bit++) crc = crc & 0x80000000u ? (crc << 1) ^ 0x04c11db7u : crc << 1;
  }
  return crc;
}

static void put_section(uint8_t *packet, unsigned pid, const uint8_t *body, size_t size) {
  memset(packet, 0xff, PACKET_BYTES);
  packet[0] = 0x47;
  packet[1] = (uint8_t)(0x40 | pid >> 8);
  packet[2] = (uint8_t)pid;
  packet[3] = 0x10;
  packet[4] = 0;
  uint8_t *section = packet + 5;
  memcpy(section, body, size);
  section[1] = (uint8_t)(0xb0 | (size + 1) >> 8);
  section[2] = (uint8_t)(size + 1);
  const uint32_t crc = crc_of(section, size);
  for (int i = 0; i < 4; i++) section[size + (size_t)i] = (uint8_t)(crc >> (24 - 8 * i));
}

static void put_programme_table(uint8_t *packet, unsigned stream, unsigned service, unsigned pmt) {
  const uint8_t body[12] = {0x00, 0, 0, (uint8_t)(stream >> 8), (uint8_t)stream, 0xc1, 0, 0,
    (uint8_t)(service >> 8), (uint8_t)service, (uint8_t)(0xe0 | pmt >> 8), (uint8_t)pmt};
  put_section(packet, 0, body, sizeof body);
}

#endif
