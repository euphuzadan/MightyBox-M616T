#ifndef FREETVBOX_PARENTAL_H
#define FREETVBOX_PARENTAL_H

#include "ui.h"
#include "ui_parental_rules.h"

#define PARENTAL_BLOCKED_LIMIT 200

void parental_load(const char *path);
int parental_read_again(void);
enum ui_rating_limit parental_limit(void);
int parental_set_limit(enum ui_rating_limit limit);
int parental_unrated_needs_pin(void);
int parental_set_unrated_needs_pin(int needs_pin);
int parental_channel_blocked(const char *uuid);
int parental_set_channel_blocked(const char *uuid, int blocked);
int parental_blocked_count(void);
int parental_copy_blocked(char (*out)[UI_CHANNEL_UUID_SIZE], int limit);
int parental_forget_streams(int (*gone)(const char *id));
int parental_any_set(void);
void parental_describe(int pin_set, struct ui_parental *out);
struct ui_pin_hours parental_hours(void);
int parental_set_hours(const struct ui_pin_hours *hours);
int parental_unlock_minutes(void);
int parental_set_unlock_minutes(int minutes);
unsigned parental_generation(void);

#endif
