#include <string.h>
#include <stdio.h>
#include "ts_tracks.h"

#define PAT_PID 0
#define PROGRAM_LIMIT 16
#define DESCRIPTOR_LANGUAGE 0x0a
#define DESCRIPTOR_TELETEXT 0x56
#define DESCRIPTOR_AC3 0x6a
#define DESCRIPTOR_EAC3 0x7a
#define DESCRIPTOR_EXTENSION 0x7f
#define EXTENSION_SUPPLEMENTARY_AUDIO 0x06
#define STREAM_PRIVATE_SECTIONS 0x05
#define STREAM_PRIVATE_DATA 0x06
#define STREAM_HEVC 0x24
#define STREAM_DSMCC_FIRST 0x0a
#define STREAM_DSMCC_LAST 0x0d
#define AUDIO_TYPE_DESCRIPTION 3
#define EDITORIAL_DESCRIPTION 1
#define TELETEXT_TYPE_SUBTITLE 2
#define TELETEXT_TYPE_HEARING 5

struct language_name {
  const char *code;
  const char *name;
};

struct stream_facts {
  char language[4];
  int description;
  int teletext_subtitle;
  uint16_t page;
  const char *private_codec;
};

static const struct language_name language_names[] = {
  {"eng", "English"}, {"aus", "English"}, {"alb", "Albanian"}, {"sqi", "Albanian"},
  {"ara", "Arabic"}, {"arm", "Armenian"}, {"hye", "Armenian"}, {"baq", "Basque"},
  {"eus", "Basque"}, {"ben", "Bengali"}, {"bos", "Bosnian"}, {"bul", "Bulgarian"},
  {"bur", "Burmese"}, {"mya", "Burmese"}, {"cat", "Catalan"}, {"chi", "Chinese"},
  {"zho", "Chinese"}, {"cmn", "Mandarin"}, {"yue", "Cantonese"}, {"cze", "Czech"},
  {"ces", "Czech"}, {"dan", "Danish"}, {"dut", "Dutch"}, {"nld", "Dutch"}, {"est", "Estonian"},
  {"fil", "Filipino"}, {"tgl", "Filipino"}, {"fin", "Finnish"}, {"fre", "French"},
  {"fra", "French"}, {"glg", "Galician"}, {"geo", "Georgian"}, {"kat", "Georgian"},
  {"ger", "German"}, {"deu", "German"}, {"gre", "Greek"}, {"ell", "Greek"}, {"guj", "Gujarati"},
  {"heb", "Hebrew"}, {"hin", "Hindi"}, {"hrv", "Croatian"}, {"hun", "Hungarian"},
  {"ice", "Icelandic"}, {"isl", "Icelandic"}, {"ind", "Indonesian"}, {"gle", "Irish"},
  {"ita", "Italian"}, {"jpn", "Japanese"}, {"kan", "Kannada"}, {"khm", "Khmer"},
  {"kor", "Korean"}, {"lav", "Latvian"}, {"lit", "Lithuanian"}, {"mac", "Macedonian"},
  {"mkd", "Macedonian"}, {"may", "Malay"}, {"msa", "Malay"}, {"mal", "Malayalam"},
  {"mlt", "Maltese"}, {"mao", "Māori"}, {"mri", "Māori"}, {"mar", "Marathi"}, {"nep", "Nepali"},
  {"nor", "Norwegian"}, {"nob", "Norwegian"}, {"per", "Persian"}, {"fas", "Persian"},
  {"pol", "Polish"}, {"por", "Portuguese"}, {"pan", "Punjabi"}, {"rum", "Romanian"},
  {"ron", "Romanian"}, {"rus", "Russian"}, {"smo", "Samoan"}, {"srp", "Serbian"},
  {"sin", "Sinhala"}, {"slo", "Slovak"}, {"slk", "Slovak"}, {"slv", "Slovenian"},
  {"som", "Somali"}, {"spa", "Spanish"}, {"swe", "Swedish"}, {"tam", "Tamil"}, {"tel", "Telugu"},
  {"tha", "Thai"}, {"tib", "Tibetan"},
  {"bod", "Tibetan"}, {"tur", "Turkish"}, {"ukr", "Ukrainian"}, {"urd", "Urdu"},
  {"vie", "Vietnamese"}, {"wel", "Welsh"}, {"cym", "Welsh"},
};

static int find_pmt_pids(const unsigned char *data, size_t size, uint16_t *pids, int limit);
static int read_program(const unsigned char *data, size_t size, uint16_t pmt_pid,
  struct ts_tracks *tracks);
static int read_streams(const unsigned char *section, unsigned end, struct ts_tracks *tracks);
static int section_is_whole(const unsigned char *section, const unsigned char *packet);
static int never_video(unsigned stream_type);
static void read_descriptors(const unsigned char *at, unsigned length, struct stream_facts *facts);
static void read_teletext(const unsigned char *at, unsigned length, struct stream_facts *facts);
static const char *audio_codec(unsigned stream_type, const struct stream_facts *facts);
static void add_audio(struct ts_tracks *tracks, uint16_t pid, const char *codec,
  const struct stream_facts *facts);
static void order_main_first(struct ts_tracks *tracks);
static const unsigned char *section_in(const unsigned char *packet, uint16_t pid);
static unsigned section_end(const unsigned char *section, const unsigned char *packet);
static void base_label(const struct ts_audio_track *track, char *out, size_t size);
static uint16_t packet_pid(const unsigned char *packet);

int ts_tracks_read_pmt(const unsigned char *data, size_t size, struct ts_tracks *tracks) {
  memset(tracks, 0, sizeof *tracks);
  uint16_t pmt_pids[PROGRAM_LIMIT];
  const int programs = find_pmt_pids(data, size, pmt_pids, PROGRAM_LIMIT);
  for (int i = 0; i < programs; i++) {
    if (!read_program(data, size, pmt_pids[i], tracks)) return 0;
  }
  return 1;
}

int ts_tracks_find(const struct ts_tracks *tracks, uint16_t pid) {
  for (int i = 0; i < tracks->audio_count; i++) if (tracks->audio[i].pid == pid) return i;
  return -1;
}

int ts_tracks_preferred(const struct ts_tracks *tracks, int prefer_description) {
  if (!prefer_description) return 0;
  for (int i = 0; i < tracks->audio_count; i++) if (tracks->audio[i].description) return i;
  return 0;
}

void ts_tracks_label(const struct ts_tracks *tracks, int index, char *out, size_t size) {
  char wanted[48];
  base_label(&tracks->audio[index], wanted, sizeof wanted);
  int same_before = 0;
  int same_total = 0;
  for (int i = 0; i < tracks->audio_count; i++) {
    char other[48];
    base_label(&tracks->audio[i], other, sizeof other);
    if (strcmp(other, wanted)) continue;
    same_total++;
    if (i < index) same_before++;
  }
  if (same_total > 1 && same_before) snprintf(out, size, "%s %d", wanted, same_before + 1);
  else snprintf(out, size, "%s", wanted);
}

const char *ts_tracks_language_name(const char *code) {
  for (size_t i = 0; i < sizeof language_names / sizeof language_names[0]; i++) {
    if (!strncmp(language_names[i].code, code, 3)) return language_names[i].name;
  }
  return NULL;
}

uint16_t ts_tracks_page_from_decimal(unsigned decimal) {
  const unsigned magazine = decimal / 100 % 8;
  const unsigned tens = decimal / 10 % 10;
  const unsigned units = decimal % 10;
  return (uint16_t)(((magazine ? magazine : 8) << 8) | (tens << 4) | units);
}

static int find_pmt_pids(const unsigned char *data, size_t size, uint16_t *pids, int limit) {
  for (size_t at = 0; at + TS_PACKET_SIZE <= size; at += TS_PACKET_SIZE) {
    const unsigned char *section = section_in(data + at, PAT_PID);
    if (!section || section[0] != 0x00) continue;
    const unsigned end = section_end(section, data + at);
    int count = 0;
    for (unsigned entry = 8; entry + 4 <= end && count < limit; entry += 4) {
      const uint16_t program = (uint16_t)((section[entry] << 8) | section[entry + 1]);
      if (!program) continue;
      pids[count++] = (uint16_t)(((section[entry + 2] & 0x1f) << 8) | section[entry + 3]);
    }
    return count;
  }
  return 0;
}

static int read_program(const unsigned char *data, size_t size, uint16_t pmt_pid,
  struct ts_tracks *tracks) {
  for (size_t at = 0; at + TS_PACKET_SIZE <= size; at += TS_PACKET_SIZE) {
    const unsigned char *section = section_in(data + at, pmt_pid);
    if (!section || section[0] != 0x02) continue;
    const unsigned end = section_end(section, data + at);
    if (end < 12) continue;
    const int failed = read_streams(section, end, tracks);
    tracks->only_sound &= !failed && section_is_whole(section, data + at);
    return failed;
  }
  return 1;
}

static int read_streams(const unsigned char *section, unsigned end, struct ts_tracks *tracks) {
  unsigned at = 12 + (((section[10] & 0x0f) << 8) | section[11]);
  int found = 0;
  int maybe_video = 0;
  while (at + 5 <= end) {
    const unsigned stream_type = section[at];
    const uint16_t pid = (uint16_t)(((section[at + 1] & 0x1f) << 8) | section[at + 2]);
    const unsigned length = ((section[at + 3] & 0x0f) << 8) | section[at + 4];
    if (at + 5 + length > end) break;
    struct stream_facts facts = {0};
    read_descriptors(section + at + 5, length, &facts);
    const char *codec = audio_codec(stream_type, &facts);
    if (codec) add_audio(tracks, pid, codec, &facts);
    maybe_video |= !codec && !never_video(stream_type);
    tracks->has_hevc |= stream_type == STREAM_HEVC;
    if (facts.teletext_subtitle && !tracks->teletext_pid) {
      tracks->teletext_pid = pid;
      tracks->subtitle_page = facts.page;
    }
    found = 1;
    at += 5 + length;
  }
  order_main_first(tracks);
  tracks->only_sound = tracks->audio_count && !maybe_video && at == end;
  return !found;
}

static int section_is_whole(const unsigned char *section, const unsigned char *packet) {
  const unsigned length = ((section[1] & 0x0f) << 8) | section[2];
  return section + 3 + length <= packet + TS_PACKET_SIZE;
}

static int never_video(unsigned stream_type) {
  return stream_type == STREAM_PRIVATE_SECTIONS || stream_type == STREAM_PRIVATE_DATA ||
    (stream_type >= STREAM_DSMCC_FIRST && stream_type <= STREAM_DSMCC_LAST);
}

static void read_descriptors(const unsigned char *at, unsigned length, struct stream_facts *facts) {
  unsigned offset = 0;
  while (offset + 2 <= length) {
    const unsigned tag = at[offset];
    const unsigned size = at[offset + 1];
    const unsigned char *body = at + offset + 2;
    if (offset + 2 + size > length) return;
    if (tag == DESCRIPTOR_LANGUAGE && size >= 4) {
      memcpy(facts->language, body, 3);
      if (body[3] == AUDIO_TYPE_DESCRIPTION) facts->description = 1;
    }
    if (tag == DESCRIPTOR_EXTENSION && size >= 2 && body[0] == EXTENSION_SUPPLEMENTARY_AUDIO) {
      if (((body[1] >> 2) & 0x1f) == EDITORIAL_DESCRIPTION) facts->description = 1;
    }
    if (tag == DESCRIPTOR_TELETEXT) read_teletext(body, size, facts);
    if (tag == DESCRIPTOR_AC3) facts->private_codec = "AC3";
    if (tag == DESCRIPTOR_EAC3) facts->private_codec = "EAC3";
    offset += 2 + size;
  }
}

static void read_teletext(const unsigned char *at, unsigned length, struct stream_facts *facts) {
  for (unsigned entry = 0; entry + 5 <= length; entry += 5) {
    const unsigned type = at[entry + 3] >> 3;
    if (type != TELETEXT_TYPE_SUBTITLE && type != TELETEXT_TYPE_HEARING) continue;
    const unsigned magazine = at[entry + 3] & 7;
    facts->teletext_subtitle = 1;
    facts->page = (uint16_t)(((magazine ? magazine : 8) << 8) | at[entry + 4]);
    return;
  }
}

static const char *audio_codec(unsigned stream_type, const struct stream_facts *facts) {
  if (stream_type == 0x03 || stream_type == 0x04) return "MPEG2AUDIO";
  if (stream_type == 0x0f) return "AAC";
  if (stream_type == 0x11) return "AAC-LATM";
  if (stream_type == 0x81) return "AC3";
  if (stream_type == 0x87) return "EAC3";
  if (stream_type == 0x06) return facts->private_codec;
  return NULL;
}

static void add_audio(struct ts_tracks *tracks, uint16_t pid, const char *codec,
  const struct stream_facts *facts) {
  if (tracks->audio_count >= TS_AUDIO_LIMIT) return;
  struct ts_audio_track *track = &tracks->audio[tracks->audio_count++];
  track->pid = pid;
  snprintf(track->codec, sizeof track->codec, "%s", codec);
  memcpy(track->language, facts->language, sizeof track->language);
  track->description = facts->description;
}

static void order_main_first(struct ts_tracks *tracks) {
  struct ts_audio_track ordered[TS_AUDIO_LIMIT];
  int used = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < tracks->audio_count; i++) {
      if (tracks->audio[i].description == pass) ordered[used++] = tracks->audio[i];
    }
  }
  memcpy(tracks->audio, ordered, sizeof ordered[0] * (size_t)used);
}

static const unsigned char *section_in(const unsigned char *packet, uint16_t pid) {
  if (packet[0] != 0x47 || !(packet[1] & 0x40) || packet_pid(packet) != pid) return NULL;
  if (!(packet[3] & 0x10)) return NULL;
  const unsigned payload = (packet[3] & 0x20) ? 5u + packet[4] : 4u;
  if (payload >= TS_PACKET_SIZE) return NULL;
  const unsigned start = payload + 1 + packet[payload];
  return start + 3 < TS_PACKET_SIZE ? packet + start : NULL;
}

static unsigned section_end(const unsigned char *section, const unsigned char *packet) {
  const unsigned length = ((section[1] & 0x0f) << 8) | section[2];
  const unsigned room = (unsigned)(packet + TS_PACKET_SIZE - section);
  const unsigned total = 3 + length;
  const unsigned usable = total < room ? total : room;
  return usable >= 4 ? usable - 4 : 0;
}

static void base_label(const struct ts_audio_track *track, char *out, size_t size) {
  const char *name = ts_tracks_language_name(track->language);
  char code[4] = "";
  for (int i = 0; i < 3 && track->language[i]; i++) {
    code[i] = (char)(track->language[i] >= 'a' && track->language[i] <= 'z'
      ? track->language[i] - 'a' + 'A'
      : track->language[i]);
    code[i + 1] = 0;
  }
  const char *shown = name ? name : code;
  if (track->description) {
    if (shown[0]) snprintf(out, size, "%s, audio description", shown);
    else snprintf(out, size, "Audio description");
    return;
  }
  snprintf(out, size, "%s", shown[0] ? shown : "Main audio");
}

static uint16_t packet_pid(const unsigned char *packet) {
  return (uint16_t)(((packet[1] & 0x1f) << 8) | packet[2]);
}
