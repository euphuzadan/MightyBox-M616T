#include <mbedtls/aes.h>
#include <mbedtls/platform_util.h>
#include <stdlib.h>
#include <string.h>
#include "part_cipher.h"

#define PART_BYTES 32768

struct part_cipher {
  mbedtls_aes_context aes;
  uint8_t start[PART_CIPHER_BLOCK];
  uint8_t waiting[PART_BYTES];
  uint8_t plain[PART_BYTES];
  size_t waits;
  size_t plain_size;
  size_t plain_read;
};

static int read_hex(const char *hex, uint8_t *out);
static int digit_of(char letter);
static void open_blocks(struct part_cipher *cipher, size_t size);
static size_t padding_of(const uint8_t *block);

struct part_cipher *part_cipher_open(const char *key_hex, const char *start_hex) {
  struct part_cipher *cipher = calloc(1, sizeof *cipher);
  if (!cipher) return NULL;
  uint8_t key[PART_CIPHER_BLOCK];
  mbedtls_aes_init(&cipher->aes);
  const int failed = read_hex(key_hex, key) || read_hex(start_hex, cipher->start) ||
    mbedtls_aes_setkey_dec(&cipher->aes, key, 8 * sizeof key);
  mbedtls_platform_zeroize(key, sizeof key);
  if (!failed) return cipher;
  part_cipher_close(cipher);
  return NULL;
}

void part_cipher_close(struct part_cipher *cipher) {
  if (!cipher) return;
  mbedtls_aes_free(&cipher->aes);
  free(cipher);
}

uint8_t *part_cipher_room(struct part_cipher *cipher, size_t *size) {
  *size = sizeof cipher->waiting - cipher->waits;
  return cipher->waiting + cipher->waits;
}

void part_cipher_take(struct part_cipher *cipher, size_t size) {
  cipher->waits += size;
  if (!cipher->waits) return;
  open_blocks(cipher, (cipher->waits - 1) / PART_CIPHER_BLOCK * PART_CIPHER_BLOCK);
}

int part_cipher_finish(struct part_cipher *cipher) {
  if (!cipher->waits) return 0;
  if (cipher->waits != PART_CIPHER_BLOCK) return -1;
  open_blocks(cipher, PART_CIPHER_BLOCK);
  const size_t padding = padding_of(cipher->plain);
  cipher->plain_size -= padding;
  return padding ? 0 : -1;
}

size_t part_cipher_read(struct part_cipher *cipher, uint8_t *out, size_t size) {
  const size_t left = cipher->plain_size - cipher->plain_read;
  if (size > left) size = left;
  memcpy(out, cipher->plain + cipher->plain_read, size);
  cipher->plain_read += size;
  return size;
}

static int read_hex(const char *hex, uint8_t *out) {
  if (!hex || strlen(hex) != PART_CIPHER_HEX) return -1;
  for (int i = 0; i < PART_CIPHER_BLOCK; i++) {
    const int high = digit_of(hex[2 * i]);
    const int low = digit_of(hex[2 * i + 1]);
    if (high < 0 || low < 0) return -1;
    out[i] = (uint8_t)(high << 4 | low);
  }
  return 0;
}

static int digit_of(char letter) {
  static const char digits[] = "0123456789abcdef0123456789ABCDEF";
  const char *at = letter ? strchr(digits, letter) : NULL;
  return at ? (int)((at - digits) % 16) : -1;
}

static void open_blocks(struct part_cipher *cipher, size_t size) {
  cipher->plain_read = 0;
  cipher->plain_size = size;
  if (!size) return;
  mbedtls_aes_crypt_cbc(&cipher->aes, MBEDTLS_AES_DECRYPT, size, cipher->start, cipher->waiting,
    cipher->plain);
  cipher->waits -= size;
  memmove(cipher->waiting, cipher->waiting + size, cipher->waits);
}

static size_t padding_of(const uint8_t *block) {
  const size_t padding = block[PART_CIPHER_BLOCK - 1];
  if (!padding || padding > PART_CIPHER_BLOCK) return 0;
  for (size_t i = PART_CIPHER_BLOCK - padding; i < PART_CIPHER_BLOCK; i++) {
    if (block[i] != padding) return 0;
  }
  return padding;
}
