#include "golf_route.h"

#include <math.h>
#include <string.h>

#define GRID 20.0f
#define COLUMNS 51
#define ROWS 31

static int cell_of(float x, float y);
static struct golf_spot cell_centre(int cell);

void golf_route_build(struct golf_route *route) {
  const struct golf_hole *hole = route->hole;
  static __thread unsigned char done[GOLF_ROUTE_CELLS];
  memset(done, 0, sizeof done);
  for (int i = 0; i < GOLF_ROUTE_CELLS; i++) route->distance[i] = GOLF_ROUTE_FAR;
  for (int i = 0; i < GOLF_ROUTE_CELLS; i++) {
    const struct golf_spot centre = cell_centre(i);
    const float away = hypotf(centre.x - hole->cup.x, centre.y - hole->cup.y);
    if (away > 2 * GRID || !golf_on_lane(hole, centre.x, centre.y)) continue;
    if (golf_clear_line(hole, hole->cup, centre)) route->distance[i] = away;
  }
  for (;;) {
    int next = -1;
    for (int i = 0; i < GOLF_ROUTE_CELLS; i++) {
      if (done[i] || route->distance[i] >= GOLF_ROUTE_FAR) continue;
      if (next < 0 || route->distance[i] < route->distance[next]) next = i;
    }
    if (next < 0) break;
    done[next] = 1;
    const struct golf_spot from = cell_centre(next);
    for (int t = 0; t < golf_tunnel_count(hole); t++) {
      const struct golf_tunnel *tunnel = &hole->tunnels[t];
      if (cell_of(tunnel->exit.x, tunnel->exit.y) != next) continue;
      const int mouth = cell_of(tunnel->mouth.x, tunnel->mouth.y);
      route->distance[mouth] = fminf(route->distance[mouth], route->distance[next]);
    }
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        const int column = next % COLUMNS + dx;
        const int row = next / COLUMNS + dy;
        if (column < 0 || column >= COLUMNS || row < 0 || row >= ROWS) continue;
        const int cell = row * COLUMNS + column;
        if (done[cell]) continue;
        const struct golf_spot to = cell_centre(cell);
        if (!golf_on_lane(hole, to.x, to.y) || !golf_clear_line(hole, from, to)) continue;
        const float through = route->distance[next] + hypotf(to.x - from.x, to.y - from.y);
        if (through < route->distance[cell]) route->distance[cell] = through;
      }
    }
  }
}

float golf_route_distance(const struct golf_route *route, float x, float y) {
  const struct golf_spot spot = {x, y};
  if (golf_clear_line(route->hole, spot, route->hole->cup)) {
    return hypotf(x - route->hole->cup.x, y - route->hole->cup.y);
  }
  float best = GOLF_ROUTE_FAR;
  const int column = (int)(x / GRID);
  const int row = (int)(y / GRID);
  for (int dy = -2; dy <= 2; dy++) {
    for (int dx = -2; dx <= 2; dx++) {
      if (column + dx < 0 || column + dx >= COLUMNS || row + dy < 0 || row + dy >= ROWS) continue;
      const int cell = (row + dy) * COLUMNS + column + dx;
      if (route->distance[cell] >= GOLF_ROUTE_FAR) continue;
      const struct golf_spot centre = cell_centre(cell);
      const float through = route->distance[cell] + hypotf(centre.x - x, centre.y - y);
      if (through < best && golf_clear_line(route->hole, spot, centre)) best = through;
    }
  }
  return best;
}

static int cell_of(float x, float y) {
  const int column = (int)fminf(fmaxf(x / GRID, 0), COLUMNS - 1);
  const int row = (int)fminf(fmaxf(y / GRID, 0), ROWS - 1);
  return row * COLUMNS + column;
}

static struct golf_spot cell_centre(int cell) {
  return (struct golf_spot){(float)(cell % COLUMNS) * GRID + GRID / 2,
    (float)(cell / COLUMNS) * GRID + GRID / 2};
}
