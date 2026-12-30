#ifndef FREETVBOX_RECORDINGS_WAIT_H
#define FREETVBOX_RECORDINGS_WAIT_H

struct recordings_wait_places {
  const char *fetch;
  const char *fetch_done;
  const char *kept;
  const char *restored;
};

int recordings_wait(const struct recordings_wait_places *places);

#endif
