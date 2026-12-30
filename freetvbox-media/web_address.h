#ifndef FREETVBOX_MEDIA_WEB_ADDRESS_H
#define FREETVBOX_MEDIA_WEB_ADDRESS_H

#include <stddef.h>
#include <time.h>

int web_address_usable(char *address);
void web_address_lower_scheme(char *address);
int web_address_host(const char *address, char *out, size_t size);
int web_address_join(const char *base, const char *next, char *out, size_t size);
int web_address_same_site(const char *one, const char *other);
int web_address_expired(const char *address, time_t now);

#endif
