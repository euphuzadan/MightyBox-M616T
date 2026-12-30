#ifndef FREETVBOX_MEDIA_PART_CIPHER_H
#define FREETVBOX_MEDIA_PART_CIPHER_H

#include <stddef.h>
#include <stdint.h>

#define PART_CIPHER_BLOCK 16
#define PART_CIPHER_HEX (2 * PART_CIPHER_BLOCK)

struct part_cipher;

struct part_cipher *part_cipher_open(const char *key_hex, const char *start_hex);
void part_cipher_close(struct part_cipher *cipher);
uint8_t *part_cipher_room(struct part_cipher *cipher, size_t *size);
void part_cipher_take(struct part_cipher *cipher, size_t size);
int part_cipher_finish(struct part_cipher *cipher);
size_t part_cipher_read(struct part_cipher *cipher, uint8_t *out, size_t size);

#endif
