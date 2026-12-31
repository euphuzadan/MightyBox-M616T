#ifndef FREETVBOX_RELAY_ROUTES_H
#define FREETVBOX_RELAY_ROUTES_H

#define MIGHTYBOX_ROUTES "/tmp/sda1/freetvbox/relay-routes.conf"
#define LIVE_RELAY_PLACES 16
#define RELAY_ROUTE_LIMIT 64

struct relay_routes {
  int count;
  int expanded;
  struct {
    char source[128];
    char target[128];
  } entries[RELAY_ROUTE_LIMIT];
};

/* Returns the effective tuner count, or zero for an invalid configuration. */
int relay_routes_load(struct relay_routes *routes, const char *path, int requested);
const char *relay_destination(const struct relay_routes *routes, const char *source);

#endif
