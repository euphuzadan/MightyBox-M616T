#ifndef FREETVBOX_PIP_LOG_H
#define FREETVBOX_PIP_LOG_H

void pip_say(const char *format, ...) __attribute__((format(printf, 1, 2)));
void pip_step(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
