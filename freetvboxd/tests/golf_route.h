#ifndef FREETVBOX_GOLF_ROUTE_H
#define FREETVBOX_GOLF_ROUTE_H

#include "ui_golf_rules.h"

#define GOLF_ROUTE_CELLS (51 * 31)
#define GOLF_ROUTE_FAR 1e9f

struct golf_route {
  const struct golf_hole *hole;
  float distance[GOLF_ROUTE_CELLS];
};

void golf_route_build(struct golf_route *route);
float golf_route_distance(const struct golf_route *route, float x, float y);

#endif
