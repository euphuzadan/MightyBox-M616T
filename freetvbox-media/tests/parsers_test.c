#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "channel_io.h"
#include "fetch_client.h"
#include "home_servers.h"
#include "text_lines.h"
#include "web_address.h"
#include "xml_reader.h"

#define ROUNDS 4000
#define DOCUMENT_BYTES 4096

static int failures;
static unsigned long long seed = 88172645463325252ULL;

struct answers {
  int channel;
  char document[DOCUMENT_BYTES];
  size_t size;
};

static unsigned random_below(unsigned limit) {
  seed ^= seed << 13;
  seed ^= seed >> 7;
  seed ^= seed << 17;
  return (unsigned)(seed % limit);
}

static void expect_text(const char *name, const char *wanted, const char *got) {
  if (!strcmp(wanted, got)) return;
  printf("FAIL %s: wanted [%s], got [%s]\n", name, wanted, got);
  failures++;
}

static void expect(const char *name, int condition) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static int valid_line(const char *text) {
  char again[TEXT_TITLE_LIMIT];
  text_utf8(text, again, sizeof again);
  for (const char *at = text; *at; at++) if ((unsigned char)*at < 0x20 || *at == 0x7f) return 0;
  return strlen(text) < TEXT_TITLE_LIMIT && !strcmp(text, again);
}

static void test_titles(void) {
  static const char *const cases[][2] = {
    {"StreamTitle='The Salt Flats - Low Tide';StreamUrl='';", "The Salt Flats - Low Tide"},
    {"StreamTitle='Don't Stop';", "Don't Stop"},
    {"StreamTitle='';", ""},
    {"StreamUrl='x';", ""},
    {"StreamTitle='No end", "No end"},
    {"StreamTitle='One\nstart 5\r\nend 9';", "One start 5 end 9"},
    {"StreamTitle='Caf\xe9';", "Caf\xc3\xa9"},
    {"StreamTitle='\xe6\x9d\xb1\xe4\xba\xac';", "\xe6\x9d\xb1\xe4\xba\xac"},
    {"StreamTitle='a\xc2\x85\x62\xe2\x80\xa8\x63\xe2\x80\xae\x64\x1b[31m';", "a b c d [31m"},
    {"StreamTitle='   ';", ""},
  };
  char title[TEXT_TITLE_LIMIT];
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    text_stream_title(cases[i][0], title, sizeof title);
    expect_text("title", cases[i][1], title);
  }
  static char packet[4081] = "StreamTitle='";
  for (size_t at = strlen(packet); at + 3 < sizeof packet; at += 3) {
    memcpy(packet + at, "\xe6\x9d\xb1", 3);
  }
  text_stream_title(packet, title, sizeof title);
  expect("a long title stops at a whole letter", strlen(title) == 198 && valid_line(title));
  text_station_name("icy-br: 128\nIcy-Name:  Surf\tFM \nicy-url: x\n", title, sizeof title);
  expect_text("station", "Surf FM", title);
  text_station_name("icy-br: 128\n", title, sizeof title);
  expect_text("no station", "", title);
  for (int round = 0; round < ROUNDS; round++) {
    const size_t size = random_below(sizeof packet - 1);
    for (size_t i = 0; i < size; i++) packet[i] = (char)(1 + random_below(255));
    packet[size] = 0;
    if (size > 40) memcpy(packet, "StreamTitle='", 13);
    text_stream_title(packet, title, sizeof title);
    expect("a random title is one clean line", valid_line(title));
  }
}

static void test_cut_letters(void) {
  char text[16];
  snprintf(text, sizeof text, "a\xe6\x9d\xb1\xe6\x9d\xb1\xe6\x9d\xb1\xe6\x9d\xb1\xe6\x9d\xb1");
  text_drop_cut_letter(text, sizeof text);
  expect_text("a cut letter goes", "a\xe6\x9d\xb1\xe6\x9d\xb1\xe6\x9d\xb1\xe6\x9d\xb1", text);
  snprintf(text, sizeof text, "Caf\xe9");
  text_drop_cut_letter(text, sizeof text);
  expect_text("a short text stays", "Caf\xe9", text);
  char line[TEXT_LINE_LIMIT * 2] = "a";
  char shown[TEXT_LINE_LIMIT * 3];
  for (int i = 0; i < 300; i++) strcat(line, "\xe6\x9d\xb1");
  text_plain_subtitle(line, strlen(line), 0, shown, sizeof shown);
  expect("a long subtitle keeps its letters", strstr(shown, "a\xe6\x9d\xb1") == shown &&
    !strstr(shown, "\xc3"));
}

static void test_addresses(void) {
  static const char *const refused[] = {"", "file:///etc/passwd", "/etc/passwd", "ftp://a/",
    "tcp://0.0.0.0:1?listen=1", "tls://a:1?listen=1", "data:text/plain,x", "crypto+http://a/",
    "concat:http://a/", "http:/a", "http://a/\r\nX: y", "http://a/\x7f", " http://a/"};
  for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
    char address[64];
    snprintf(address, sizeof address, "%s", refused[i]);
    expect(refused[i], !web_address_usable(address));
  }
  char address[] = "HTTPs://Example.com/A b";
  expect("a web address", web_address_usable(address));
  expect_text("a small scheme", "https://Example.com/A b", address);
}

static void test_same_site(void) {
  static const char base[] = "https://a.example:8443/live/x.m3u8?t=1";
  static const char *const same[] = {"https://a.example:8443/part.ts", "https://A.example:8443",
    "https://a.example:8443?x"};
  static const char *const other[] = {"http://a.example:8443/x", "https://a.example/x",
    "https://a.example:84430/x", "https://a.example.b:8443/x", "https://u@a.example:8443/x", ""};
  for (size_t i = 0; i < sizeof same / sizeof same[0]; i++) {
    expect(same[i], web_address_same_site(base, same[i]));
  }
  for (size_t i = 0; i < sizeof other / sizeof other[0]; i++) {
    expect(other[i], !web_address_same_site(base, other[i]));
  }
  expect("a longer host", !web_address_same_site("https://a.example/x", "https://a.example.b/x"));
}

static void test_expiry(void) {
  static const char *const passed[] = {"http://a/x?expires=1000000000", "http://a/x?b=1&Exp=1000000000",
    "http://a/exp=1000000000~hmac=1/x.m3u8", "http://a/x?token=st=1~exp=1000000000~acl=*"};
  static const char *const good[] = {"http://a/x", "http://a/x?expires=1000000002", "http://a/x?expires=",
    "http://a/x?expires=3600", "http://a/x?expires=10000000000", "http://a/x?myexp=1000000000",
    "http://a/x?expires", "http://a/"};
  for (size_t i = 0; i < sizeof passed / sizeof passed[0]; i++) {
    expect(passed[i], web_address_expired(passed[i], 1000000001));
  }
  for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
    expect(good[i], !web_address_expired(good[i], 1000000001));
  }
}

static void *answer(void *argument) {
  const struct answers *answers = argument;
  struct fetch_request request;
  static __thread char ignored[FETCH_QUESTION_LIMIT];
  size_t sent = 0;
  while (!channel_read(answers->channel, &request, sizeof request)) {
    struct fetch_reply reply = {0};
    if (request.action == FETCH_READ) {
      const size_t left = answers->size - sent;
      reply.result = (int32_t)(left < request.size ? left : request.size);
      if (channel_write(answers->channel, &reply, sizeof reply)) break;
      if (channel_write(answers->channel, answers->document + sent, (size_t)reply.result)) break;
      sent += (size_t)reply.result;
      continue;
    }
    if (request.size > sizeof ignored) break;
    if (channel_read(answers->channel, ignored, request.size)) break;
    sent = 0;
    if (channel_write(answers->channel, &reply, sizeof reply)) break;
  }
  close(answers->channel);
  return NULL;
}

static void damage(char *text, size_t *size) {
  static const char *const pieces[] = {"<", ">", "&", "&#x", "&#99999999999;", "\"", "'", "/>",
    "<![CDATA[", "]]>", "<!--", "&lt;item id=&quot;", "</Result>", "<Result>", "=\"", "\xff"};
  const unsigned changes = 1 + random_below(8);
  for (unsigned i = 0; i < changes && *size; i++) {
    const size_t at = random_below((unsigned)*size);
    if (random_below(3) == 0) *size = at;
    else if (random_below(2)) text[at] = (char)random_below(256);
    else {
      const char *piece = pieces[random_below(sizeof pieces / sizeof pieces[0])];
      for (size_t j = 0; piece[j] && at + j < *size; j++) text[at + j] = piece[j];
    }
  }
}

static void test_home_answers(void) {
  static const char whole[] = "<s:Envelope><s:Body><u:BrowseResponse><Result>"
    "&lt;DIDL-Lite&gt;&lt;container id=&quot;a&amp;amp;b&quot; childCount=&quot;3&quot;&gt;"
    "&lt;dc:title&gt;Many&lt;/dc:title&gt;&lt;/container&gt;"
    "&lt;item id=&quot;v&quot;&gt;&lt;dc:title&gt;Trip &amp;amp; &amp;#x6771;&lt;/dc:title&gt;"
    "&lt;upnp:class&gt;object.item.videoItem&lt;/upnp:class&gt;&lt;dc:date&gt;2026-11-14"
    "&lt;/dc:date&gt;&lt;res protocolInfo=&quot;http-get:*:video/mp4:*&quot; size=&quot;1000&quot;"
    " duration=&quot;0:00:12.5&quot; resolution=&quot;640x360&quot;&gt;http://192.0.2.7:8200/a.mp4"
    "&lt;/res&gt;&lt;/item&gt;&lt;/DIDL-Lite&gt;</Result><NumberReturned>2</NumberReturned>"
    "<TotalMatches>2</TotalMatches></u:BrowseResponse></s:Body></s:Envelope>";
  FILE *nothing = fopen("/dev/null", "w");
  for (int round = 0; round <= ROUNDS; round++) {
    int pair[2];
    if (!nothing || socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) {
      expect("a channel", 0);
      return;
    }
    static struct answers answers;
    answers.channel = pair[1];
    answers.size = sizeof whole - 1;
    memcpy(answers.document, whole, sizeof whole);
    if (round) damage(answers.document, &answers.size);
    pthread_t thread;
    pthread_create(&thread, NULL, answer, &answers);
    const int failed = home_server_browse(pair[0], "http://192.0.2.7:8200/ctl", "0", 1, nothing);
    if (!round) expect("a whole answer reads", !failed);
    close(pair[0]);
    pthread_join(thread, NULL);
  }
  fclose(nothing);
}

static void browse(const char *document, size_t size, char *out, size_t room) {
  int pair[2];
  static struct answers answers;
  FILE *rows = tmpfile();
  if (!rows || socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) exit(2);
  answers.channel = pair[1];
  answers.size = size;
  memcpy(answers.document, document, size);
  pthread_t thread;
  pthread_create(&thread, NULL, answer, &answers);
  expect("a real answer reads",
    !home_server_browse(pair[0], "http://192.0.2.7:8200/ctl", "0", 0, rows));
  close(pair[0]);
  pthread_join(thread, NULL);
  rewind(rows);
  out[fread(out, 1, room - 1, rows)] = 0;
  fclose(rows);
}

static int count_of(const char *text, const char *word) {
  int count = 0;
  for (const char *at = strstr(text, word); at; at = strstr(at + 1, word)) count++;
  return count;
}

static void browse_item(const char *inside, char *rows, size_t room) {
  static char document[8192];
  const int size = snprintf(document, sizeof document,
    "<s:Envelope><s:Body><u:BrowseResponse><Result><![CDATA[<DIDL-Lite><item id=\"7\">"
    "<dc:title>Film</dc:title>%s</item></DIDL-Lite>]]></Result><NumberReturned>1</NumberReturned>"
    "<TotalMatches>1</TotalMatches></u:BrowseResponse></s:Body></s:Envelope>", inside);
  browse(document, (size_t)size, rows, room);
}

static void test_ways_to_list_subtitles(void) {
#define VIDEO "<upnp:class>object.item.videoItem</upnp:class>"
#define FILM "<res protocolInfo=\"http-get:*:video/mp4:*\" size=\"9\">http://192.0.2.7:8200/f.mp4</res>"
#define BESIDE "\"subtitles\":\"http://192.0.2.7:8200/f.srt\""
  static const struct {
    const char *what;
    const char *item;
    int found;
  } rows[] = {
    {"text/srt before the film", VIDEO "<res protocolInfo=\"http-get:*:text/srt:*\">"
      "http://192.0.2.7:8200/f.srt</res>" FILM, 1},
    {"application/x-subrip", FILM "<res protocolInfo=\"http-get:*:application/x-subrip:*\">"
      "http://192.0.2.7:8200/f.srt</res>" VIDEO, 1},
    {"sec:CaptionInfoEx", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\">"
      "http://192.0.2.7:8200/f.srt</sec:CaptionInfoEx>", 1},
    {"sec:CaptionInfo with no type", VIDEO FILM "<sec:CaptionInfo>"
      "http://192.0.2.7:8200/f.srt</sec:CaptionInfo>", 1},
    {"pv:subtitleFileUri", VIDEO "<res protocolInfo=\"http-get:*:video/mp4:*\" "
      "pv:subtitleFileType=\"SRT\" pv:subtitleFileUri=\"http://192.0.2.7:8200/f.srt\">"
      "http://192.0.2.7:8200/f.mp4</res>", 1},
    {"the first of two", VIDEO FILM "<res protocolInfo=\"http-get:*:text/srt:*\">"
      "http://192.0.2.7:8200/f.srt</res><res protocolInfo=\"http-get:*:text/srt:*\">"
      "http://192.0.2.7:8200/g.srt</res>", 1},
    {"another device", VIDEO FILM "<res protocolInfo=\"http-get:*:text/srt:*\">"
      "http://192.0.2.8:8200/f.srt</res>", 0},
    {"a secure address", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\">"
      "https://192.0.2.7/f.srt</sec:CaptionInfoEx>", 0},
    {"a file address", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\">"
      "file:///f.srt</sec:CaptionInfoEx>", 0},
    {"a name before the host", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\">"
      "http://192.0.2.7@192.0.2.8/f.srt</sec:CaptionInfoEx>", 0},
    {"another format", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"smi\">"
      "http://192.0.2.7:8200/f.smi</sec:CaptionInfoEx><res protocolInfo=\"http-get:*:text/vtt:*\">"
      "http://192.0.2.7:8200/f.vtt</res>", 0},
    {"an empty element", VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\"/>", 0},
    {"a song", "<upnp:class>object.item.audioItem</upnp:class>"
      "<res protocolInfo=\"http-get:*:audio/mpeg:*\">http://192.0.2.7:8200/f.mp4</res>"
      "<res protocolInfo=\"http-get:*:text/srt:*\">http://192.0.2.7:8200/f.srt</res>", 0},
  };
  static char out[8192];
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    browse_item(rows[i].item, out, sizeof out);
    expect(rows[i].what, strstr(out, "\"address\":\"http://192.0.2.7:8200/f.mp4\"") != NULL);
    expect(rows[i].what, (strstr(out, BESIDE) != NULL) == rows[i].found);
    expect(rows[i].what, count_of(out, "\"subtitles\"") == rows[i].found);
  }
  static char item[4096];
  static char letters[1200];
  memset(letters, 'a', sizeof letters - 1);
  snprintf(item, sizeof item, VIDEO FILM "<sec:CaptionInfoEx sec:type=\"srt\">"
    "http://192.0.2.7:8200/%s.srt</sec:CaptionInfoEx>", letters);
  browse_item(item, out, sizeof out);
  expect("an address that is too long", !count_of(out, "\"subtitles\""));
}

static void test_caption_header(void) {
  char out[32];
  text_caption_address("icy-name: x\nCaptionInfo.sec:  http://a/b.srt \nicy-br: 1\n", out,
    sizeof out);
  expect("the header", !strcmp(out, "http://a/b.srt"));
  text_caption_address("icy-name: CaptionInfo.sec: x\n", out, sizeof out);
  expect("no header", !out[0]);
  text_caption_address("captioninfo.sec: http://a/0123456789012345678901234567890.srt\n", out,
    sizeof out);
  expect("a header that is too long", !out[0]);
}

static void test_film_with_subtitles(void) {
  static char film[8192];
  static char rows[8192];
  FILE *file = fopen("freetvbox-media/tests/minidlna-films.xml", "r");
  if (!file) exit(2);
  const size_t size = fread(film, 1, sizeof film - 1, file);
  fclose(file);
  browse(film, size, rows, sizeof rows);
  expect("the film stays the film", strstr(rows,
    "\"address\":\"http://192.0.2.7:8200/MediaItems/24.mkv\"") != NULL);
  expect("with its subtitles", strstr(rows,
    "\"subtitles\":\"http://192.0.2.7:8200/Captions/24.srt\"}") != NULL);
  expect("and only that film has them", count_of(rows, "\"subtitles\"") == 1);
  expect("with its size", strstr(rows, "\"bytes\":18041768,\"seconds\":45") != NULL);
  static const char subtitles[] = "text/srt";
  static const char picture[] = "image/xy";
  memcpy(strstr(film, subtitles), picture, sizeof picture - 1);
  browse(film, size, rows, sizeof rows);
  expect("a picture is not its subtitles", !strstr(rows, "subtitles"));
  expect("a picture of a film is not the film", strstr(rows, "/MediaItems/24.mkv") != NULL);
  static const char wide[] = "size=\"18041768\"";
  memset(strstr(film, wide), ' ', sizeof wide - 1);
  browse(film, size, rows, sizeof rows);
  expect("also when no address has a size", strstr(rows, "/MediaItems/24.mkv") != NULL);
}

int main(void) {
  test_titles();
  test_cut_letters();
  test_addresses();
  test_same_site();
  test_expiry();
  test_home_answers();
  test_film_with_subtitles();
  test_ways_to_list_subtitles();
  test_caption_header();
  if (!failures) printf("parser tests passed\n");
  return failures != 0;
}
