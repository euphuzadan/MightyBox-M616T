/* Resolve the real local firmware's Thumb symbol. Never execute or bundle it.
 * The public length API is stubbed. No private stream layout is available. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include "vendor_player_2622.h"
static void *length_symbol;
static void *lookup(void *handle, const char *name) {
  return handle == RTLD_NEXT && !strcmp(name, "ymm_stream_getLength") ? length_symbol : NULL;
}
#define TEST_ARM_LENGTH_SYMBOL 1
#define dlsym lookup
#include "../vendor_player.c"
#undef dlsym
#include "maker_library_file.h"

/* Give the mock enough storage even for the unused direct path. Check
 * every byte afterwards, including the area used by the other ABI. */
static char opaque[48500] __attribute__((aligned(16)));
static const char untouched[sizeof opaque];
static int private_probe;
char *ymm_stream_handle_get(int slot) { return slot ? NULL : opaque; }
int ymm_stream_getLength(void *stream, int64_t *bytes) {
  if (stream != opaque) return 1;
  *bytes = 5000000000LL;
  return 0;
}
int ymm_stream_playerGetTotalTime(int slot, uint32_t *milliseconds) {
  (void)slot;
  (void)milliseconds;
  private_probe++;
  return 1;
}

int main(void) {
  char digest[2 * SHA256_BYTES + 1];
  if (sha256_file_hex(LIBRARY_PATH, digest, NULL) ||
      strcmp(digest, LIBRARY_2622_SHA256)) {
    fputs("Missing or unexpected 1.0.2622 library\n", stderr);
    return 1;
  }

  struct maker_library_file library;
  if (library_open(&library, LIBRARY_PATH)) {
    fputs("Cannot read 1.0.2622 library\n", stderr);
    return 1;
  }

  uint32_t symbol = 0;
  uint32_t size = 0;
  const int found = !library_function(&library.image, "ymm_stream_getLength", &symbol, &size);
  const uint32_t address = symbol & ~THUMB_BIT;
  const int located = found && symbol == LENGTH_2622_ADDRESS + 1 && size == 62 &&
    size >= LENGTH_CODE_BYTES && address <= library.memory_size &&
    size <= library.memory_size - address;
  uint64_t bytes = 0;
  if (located) length_symbol = library.memory + symbol;
  const int compatible = located && vendor_library_growth() == VENDOR_GROWTH_REOPEN_2622 &&
    !vendor_length_code_known(library.memory + address) &&
    !vendor_file_length(&bytes) && bytes == 5000000000ULL && vendor_requires_reopen() &&
    vendor_grow(bytes + 1880, 600000) == VENDOR_REFUSED && !private_probe &&
    !memcmp(opaque, untouched, sizeof opaque);
  length_symbol = NULL;
  const int missing_safe = vendor_library_growth() == VENDOR_GROWTH_UNKNOWN &&
    !vendor_file_length(&bytes) && vendor_requires_reopen() && !private_probe;
  free(library.memory);
  free(library.file);
  if (!compatible || !missing_safe) {
    fputs("Expected safe public API playback on firmware 1.0.2622\n", stderr);
    return 1;
  }
  puts("vendor_player_2622_test: REOPEN 1.0.2622, 64-bit length, no private stream access");
  return 0;
}
