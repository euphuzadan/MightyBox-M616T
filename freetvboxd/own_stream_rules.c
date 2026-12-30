#include <arpa/inet.h>
#include <ctype.h>
#include <netinet/in.h>
#include <stdint.h>
#include <strings.h>
#include "own_stream_rules.h"

#define PORT_DIGITS 5
#define PORT_LIMIT 65535

struct block {
  uint32_t network;
  int bits;
};

struct span {
  uint32_t first;
  uint32_t last;
};

static const struct block home_blocks[] = {
  {0x00000000, 8}, {0x0a000000, 8}, {0x64400000, 10}, {0x7f000000, 8}, {0xa9fe0000, 16},
  {0xac100000, 12}, {0xc0000000, 24}, {0xc0a80000, 16}, {0xc6120000, 15}, {0xe0000000, 3},
};
static const char *const home_names[] = {"localhost", "local", "lan", "home", "internal",
  "home.arpa", "localdomain"};
static const struct span unseen[] = {
  {0x0000, 0x001f}, {0x007f, 0x009f}, {0x00ad, 0x00ad}, {0x061c, 0x061c}, {0x180e, 0x180e},
  {0x200b, 0x200f}, {0x2028, 0x202e}, {0x2060, 0x206f}, {0xfe00, 0xfe0f}, {0xfeff, 0xfeff},
  {0xfff0, 0xffff}, {0xe0000, 0x10ffff},
};
#define COUNT(list) (sizeof list / sizeof list[0])

static const char *after_scheme(const char *address);
static int host_good(const char *host);
static int port_good(const char *port);
static int name_ends_with(const char *host, const char *ending);
static int four_public(uint32_t host);
static int six_public(const struct in6_addr *host);
static int read_character(const unsigned char **at, uint32_t *character);
static int is_unseen(uint32_t character);

int own_stream_address_long(const char *address) {
  return strlen(address) >= OWN_STREAM_ADDRESS_SIZE;
}

int own_stream_address_good(const char *address) {
  if (own_stream_address_long(address)) return 0;
  for (const unsigned char *at = (const unsigned char *)address; *at; at++) {
    if (*at <= ' ' || *at > '~' || strchr("\"<>\\^`{|}", *at)) return 0;
  }
  const char *authority = after_scheme(address);
  if (!authority) return 0;
  const size_t length = strcspn(authority, "/?#");
  char host[OWN_STREAM_HOST_SIZE + PORT_DIGITS + 4];
  if (!length || length >= sizeof host || memchr(authority, '@', length)) return 0;
  memcpy(host, authority, length);
  host[length] = 0;
  char *after = host[0] == '[' ? strchr(host, ']') : host;
  if (!after) return 0;
  char *port = strchr(after, ':');
  if (host[0] == '[' && after[1] && port != after + 1) return 0;
  if (port) *port++ = 0;
  return (!port || port_good(port)) && host_good(host);
}

size_t own_stream_host_end(const char *address) {
  const char *authority = after_scheme(address);
  if (!authority) return 0;
  return (size_t)(authority - address) + strcspn(authority, "/?#");
}

void own_stream_fold_text(const char *text, char *out, size_t size) {
  const unsigned char *at = (const unsigned char *)text;
  size_t used = 0;
  int space_due = 0;
  while (*at) {
    const unsigned char *start = at;
    uint32_t character = 0;
    const int read = !read_character(&at, &character);
    if (!read || is_unseen(character) || character == ' ' || character == 0xa0) {
      space_due |= !read || character <= ' ' || character == 0xa0 || character == 0x2028 ||
        character == 0x2029;
      continue;
    }
    const size_t bytes = (size_t)(at - start);
    const size_t gap = space_due && used;
    if (used + gap + bytes >= size) break;
    if (gap) out[used++] = ' ';
    memcpy(out + used, start, bytes);
    used += bytes;
    space_due = 0;
  }
  if (size) out[used] = 0;
}

static const char *after_scheme(const char *address) {
  if (!strncasecmp(address, "http://", 7)) return address + 7;
  return strncasecmp(address, "https://", 8) ? NULL : address + 8;
}

static int host_good(const char *host) {
  if (host[0] == '[') {
    char literal[INET6_ADDRSTRLEN + 1];
    const size_t length = strcspn(host + 1, "]");
    if (length >= sizeof literal) return 0;
    memcpy(literal, host + 1, length);
    literal[length] = 0;
    struct in6_addr six;
    return inet_pton(AF_INET6, literal, &six) == 1 && six_public(&six);
  }
  const size_t length = strlen(host);
  if (!length || length >= OWN_STREAM_HOST_SIZE || host[0] == '.' || strstr(host, "..")) return 0;
  for (const char *at = host; *at; at++) {
    if (!isalnum((unsigned char)*at) && *at != '-' && *at != '.' && *at != '_') return 0;
  }
  struct in_addr four;
  if (inet_aton(host, &four)) return four_public(ntohl(four.s_addr));
  if (!strchr(host, '.')) return 0;
  for (size_t i = 0; i < COUNT(home_names); i++) if (name_ends_with(host, home_names[i])) return 0;
  return 1;
}

static int port_good(const char *port) {
  const size_t digits = strspn(port, "0123456789");
  if (!digits || digits > PORT_DIGITS || port[digits]) return 0;
  int number = 0;
  for (const char *at = port; *at; at++) number = number * 10 + *at - '0';
  return number > 0 && number <= PORT_LIMIT;
}

static int name_ends_with(const char *host, const char *ending) {
  size_t length = strlen(host);
  const size_t wanted = strlen(ending);
  if (host[length - 1] == '.') length--;
  if (length < wanted || strncasecmp(host + length - wanted, ending, wanted)) return 0;
  return length == wanted || host[length - wanted - 1] == '.';
}

static int four_public(uint32_t host) {
  for (size_t i = 0; i < COUNT(home_blocks); i++) {
    const uint32_t mask = 0xffffffffU << (32 - home_blocks[i].bits);
    if ((host & mask) == home_blocks[i].network) return 0;
  }
  return 1;
}

static int six_public(const struct in6_addr *host) {
  const uint8_t *bytes = host->s6_addr;
  const int global = (bytes[0] & 0xe0) == 0x20;
  const int six_to_four = bytes[0] == 0x20 && bytes[1] == 0x02;
  const int teredo = bytes[0] == 0x20 && bytes[1] == 0x01 && !bytes[2] && !bytes[3];
  return global && !six_to_four && !teredo;
}

static int read_character(const unsigned char **at, uint32_t *character) {
  static const uint32_t lowest[] = {0, 0, 0x80, 0x800, 0x10000};
  const unsigned char first = *(*at)++;
  const int size = first < 0x80 ? 1 : first >= 0xc2 && first < 0xe0 ? 2 : first >= 0xe0 && first < 0xf0
    ? 3 : first >= 0xf0 && first < 0xf5 ? 4 : 0;
  if (!size) return -1;
  uint32_t value = size == 1 ? first : first & (0x7fU >> size);
  for (int i = 1; i < size; i++) {
    if ((**at & 0xc0) != 0x80) return -1;
    value = value << 6 | (*(*at)++ & 0x3fU);
  }
  if (value < lowest[size] || (value >= 0xd800 && value < 0xe000) || value > 0x10ffff) return -1;
  *character = value;
  return 0;
}

static int is_unseen(uint32_t character) {
  for (size_t i = 0; i < COUNT(unseen); i++) {
    if (character >= unseen[i].first && character <= unseen[i].last) return 1;
  }
  return 0;
}
