#ifndef FREETVBOX_OWN_STREAM_REASONS_H
#define FREETVBOX_OWN_STREAM_REASONS_H

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define OWN_STREAM_REASON_SIZE 256

struct own_stream_reason {
  const char *refusal;
  const char *text;
  const char *brief;
  const char *advice;
};

static const struct own_stream_reason own_stream_reasons[] = {
  {"no_response", "There is no response from this address", "No response",
    "Check it for a typing mistake, or try again later."},
  {"timeout", "The site took too long to answer", "Too slow to answer", "Try again later."},
  {"stopped", "The stream stopped", "Stopped", "Try again later."},
  {"site_error", "The site has a fault", "Fault at the site", "Try again later."},
  {"not_found", "There is no stream at this address", "Not found",
    "Look for a new address on the website."},
  {"refused_by_site", "The site refused access. The stream may play only in its own country",
    "Access refused", "An old address can cause this too. Look for a new one on the website."},
  {"address_expired", "This address has expired", "Address expired",
    "Look on the website for an address that stays the same."},
  {"too_many_redirects", "This address redirects too many times", "Redirects too often",
    "Look for another address on the website."},
  {"certificate", "The security certificate of the site isn't valid", "Certificate not valid",
    "Only the owner of the site can fix that."},
  {"address_too_long", "This address is too long", "Address too long",
    "Look for a shorter one on the website."},
  {"kind_not_supported", "DASH streams (.mpd) can't play", "DASH can't play",
    "Look for an address that ends in `.m3u8`."},
  {"stream_key", "The key to this stream is missing or wrong", "Key missing",
    "Look for another address on the website."},
  {"copy_protected", "This stream is copy protected, so it can't play", "Copy protected", ""},
  {"web_page", "This address opens a web page, not a stream", "Opens a web page",
    "On the website, find the link for other players. It often ends in `.mp3`, `.aac` or `.m3u8`."},
  {"address_refused", "This address leads to a device at home", "Address at home",
    "Use an address on the internet."},
  {"no_random", "The box can't make a secure connection yet", "No secure connection",
    "Try again in a minute."},
  {"unreadable", "The box can't play what is at this address", "Can't play",
    "Check that it's the address for other players."},
  {"nothing_to_play", "This stream has no picture or sound", "No picture or sound", ""},
  {"video_size", "The picture of this stream is larger than Full HD, so it can't play",
    "Picture too large", ""},
  {"video_codec", "The box can't play this kind of video", "This kind of video can't play", ""},
  {"video_colour", "The box can't play this kind of video", "This kind of video can't play", ""},
  {"audio_codec", "The box can't play this kind of sound", "This kind of sound can't play", ""},
};
#define OWN_STREAM_REASON_COUNT (sizeof own_stream_reasons / sizeof own_stream_reasons[0])

static inline const struct own_stream_reason *own_stream_reason_of(const char *refusal) {
  static const struct own_stream_reason unknown = {"", "The box can't play this stream",
    "Can't play", ""};
  for (size_t i = 0; i < OWN_STREAM_REASON_COUNT; i++) {
    if (!strcmp(own_stream_reasons[i].refusal, refusal)) return &own_stream_reasons[i];
  }
  return &unknown;
}

static inline void own_stream_reason_write(const char *refusal, const char *codec, char *out,
  size_t size) {
  const struct own_stream_reason *reason = own_stream_reason_of(refusal);
  char kind[32] = "";
  const int wrong_codec = !strcmp(refusal, "video_codec") || !strcmp(refusal, "audio_codec");
  if (wrong_codec && codec[0]) snprintf(kind, sizeof kind, " (%.24s)", codec);
  for (char *at = kind; *at; at++) *at = (char)toupper((unsigned char)*at);
  snprintf(out, size, "%s%s.%s%s", reason->text, kind, reason->advice[0] ? " " : "",
    reason->advice);
}

#endif
