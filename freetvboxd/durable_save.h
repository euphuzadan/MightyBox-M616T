#ifndef FREETVBOX_DURABLE_SAVE_H
#define FREETVBOX_DURABLE_SAVE_H

#include <stdio.h>

#define DURABLE_SAVE_SLOTS 12
#define DURABLE_SAVE_POLL_MS 100

typedef void (*durable_save_fill)(FILE *file);

void durable_save_later(const char *path, durable_save_fill fill, int delay_ms);
void durable_save_refuse(void);
void durable_save_soon(void);
void durable_save_flush(void);

#endif
