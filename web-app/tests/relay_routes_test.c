#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../relay_routes.h"

static void write_config(const char *path, const char *text) {
  FILE *file = fopen(path, "wb");
  assert(file);
  assert(fputs(text, file) >= 0);
  assert(!fclose(file));
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const char *path = argv[1];
  struct relay_routes routes;
  for (int i = 1; i <= 4; ++i) {
    assert(relay_routes_load(&routes, path, i) == i);
    assert(!routes.count);
  }
  write_config(path, "A|local\nB|Remote");
  assert(relay_routes_load(&routes, path, 3) == 3);
  assert(!strcmp(relay_destination(&routes, "A"), "local"));
  assert(!strcmp(relay_destination(&routes, "B"), "Remote"));
  assert(!relay_destination(&routes, "b"));
  write_config(path, "# Example\r\nslots=16\r\nA|Other\r\n\r\nB|local\r\n");
  assert(!strcmp(relay_destination(&routes, "B"), "Remote")); /* stable request snapshot */
  for (int i = 1; i <= 4; ++i)
    assert(relay_routes_load(&routes, path, i) == (i == 1 ? 1 : 16));
  assert(relay_routes_load(&routes, path, 5) == 1);
  assert(relay_routes_load(&routes, path, 0) == 1);
  const char *invalid[] = {"", "# only", "slots=16", "slots=16\nA|local", "A|",
    "|B", "A|B|C", "A|B\nA|local", "bad\nA|B", "slots=16\nslots=16\nA|B",
    "slots=32\nA|B", "A|B\nslots=16"};
  for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
    write_config(path, invalid[i]);
    assert(!relay_routes_load(&routes, path, 2));
  }
  char long_line[260];
  memset(long_line, 'a', sizeof long_line);
  memcpy(long_line, "A|", 2);
  long_line[sizeof long_line - 1] = 0;
  write_config(path, long_line);
  assert(!relay_routes_load(&routes, path, 2));
  assert(!relay_routes_load(&routes, ".", 2));
  return 0;
}
