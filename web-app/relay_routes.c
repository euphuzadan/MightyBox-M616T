#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "../freetvboxd/tuner_sharing.h"
#include "relay_routes.h"

const char *relay_destination(const struct relay_routes *routes, const char *source) {
  for (int i = 0; i < routes->count; ++i) {
    if (!strcmp(routes->entries[i].source, source)) return routes->entries[i].target;
  }
  return NULL;
}

static int parse_routes(struct relay_routes *routes, FILE *file) {
  char line[257];
  int secondary = 0;
  for (;;) {
    size_t n = 0;
    int c;
    while ((c = fgetc(file)) != EOF && c != '\n') {
      if (!c || n == sizeof line - 1) return 0;
      line[n++] = (char)c;
    }
    if (ferror(file)) return 0;
    if (!n && c == EOF) break;
    if (n && line[n-1] == '\r') --n;
    line[n] = 0;
    if (!n || line[0] == '#') continue;
    if (!strcmp(line, "slots=16")) {
      if (routes->expanded || routes->count) return 0;
      routes->expanded = 1;
      continue;
    }
    char *target = strchr(line, '|');
    if (!target || routes->count == RELAY_ROUTE_LIMIT || strchr(line, '\r')) return 0;
    *target++ = 0;
    if (!*line || !*target || strchr(target, '|') || relay_destination(routes, line) ||
        strlen(line) >= sizeof routes->entries[0].source ||
        strlen(target) >= sizeof routes->entries[0].target) return 0;
    if (strcmp(target, "local")) secondary = 1;
    strcpy(routes->entries[routes->count].source, line);
    strcpy(routes->entries[routes->count].target, target);
    ++routes->count;
  }
  return routes->count && (!routes->expanded || secondary);
}

int relay_routes_load(struct relay_routes *routes, const char *path, int requested) {
  routes->count = routes->expanded = 0;
  const int count = tuner_sharing_count(requested);
  FILE *file = fopen(path, "rb");
  if (!file) return errno == ENOENT ? count : 0;
  const int valid = parse_routes(routes, file);
  if (fclose(file) || !valid) return 0;
  return routes->expanded && count >= 2 ? LIVE_RELAY_PLACES : count;
}
