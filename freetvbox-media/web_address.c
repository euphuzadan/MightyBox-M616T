#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "web_address.h"

#define PLAIN "http://"
#define SECURE "https://"
#define DELETE_LETTER 0x7f
#define TIME_DIGITS 10

static int passed_time(const char *digits, time_t now);

int web_address_usable(char *address) {
  const int plain = !strncasecmp(address, PLAIN, strlen(PLAIN));
  const int secure = !strncasecmp(address, SECURE, strlen(SECURE));
  if (!plain && !secure) return 0;
  for (const unsigned char *at = (const unsigned char *)address; *at; at++) {
    if (*at < ' ' || *at == DELETE_LETTER) return 0;
  }
  web_address_lower_scheme(address);
  return 1;
}

void web_address_lower_scheme(char *address) {
  const size_t length = strcspn(address, ":/?#");
  for (size_t i = 0; address[length] == ':' && i < length; i++) {
    address[i] = (char)tolower((unsigned char)address[i]);
  }
}

int web_address_host(const char *address, char *out, size_t size) {
  if (strncasecmp(address, PLAIN, strlen(PLAIN))) return -1;
  const char *host = address + strlen(PLAIN);
  const size_t whole = strcspn(host, "/?#");
  const size_t length = strcspn(host, ":/?#");
  if (!length || length >= size || memchr(host, '@', whole) || host[0] == '[') return -1;
  memcpy(out, host, length);
  out[length] = 0;
  return 0;
}

int web_address_join(const char *base, const char *next, char *out, size_t size) {
  int used = 0;
  if (strstr(next, "://")) used = snprintf(out, size, "%s", next);
  else {
    if (strncasecmp(base, PLAIN, strlen(PLAIN))) return -1;
    const char *path = base + strlen(PLAIN) + strcspn(base + strlen(PLAIN), "/?#");
    if (*next != '/') {
      const char *slash = strrchr(path, '/');
      if (slash) path = slash;
    }
    used = snprintf(out, size, "%.*s%s%s", (int)(path - base), base, *next == '/' ? "" : "/", next);
  }
  return used > 0 && (size_t)used < size ? 0 : -1;
}

int web_address_same_site(const char *one, const char *other) {
  const char *host = strstr(one, "://");
  if (!host) return 0;
  const size_t length = (size_t)(host - one) + 3 + strcspn(host + 3, "/?#");
  return !strncasecmp(one, other, length) && (!other[length] || strchr("/?#", other[length]));
}

int web_address_expired(const char *address, time_t now) {
  static const char *const names[] = {"expires=", "expire=", "exp="};
  for (const char *at = address; (at = strpbrk(at, "?&~;/")); ) {
    at++;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
      const size_t length = strlen(names[i]);
      if (!strncasecmp(at, names[i], length) && passed_time(at + length, now)) return 1;
    }
  }
  return 0;
}

static int passed_time(const char *digits, time_t now) {
  return strspn(digits, "0123456789") == TIME_DIGITS && strtoll(digits, NULL, 10) < now;
}
