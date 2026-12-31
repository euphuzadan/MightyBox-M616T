#include <stdio.h>
#include <string.h>
#include "ui_title_text.h"

#define LIMIT 20

static int failures;

static void expect_text(const char *got, const char *wanted, const char *name) {
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: got \"%s\", wanted \"%s\"\n", name, got, wanted);
  failures++;
}

static void expect_title(const char *typed, const char *wanted, const char *name) {
  char out[UI_TITLE_TEXT_BYTES];
  ui_title_text_clean(typed, out, sizeof out, LIMIT);
  expect_text(out, wanted, name);
}

static void expect_network(const char *title, const char *wanted, const char *name) {
  char out[UI_TITLE_TEXT_BYTES];
  ui_title_network_name(title, out, sizeof out);
  expect_text(out, wanted, name);
}

static void check_titles(void) {
  expect_title("  Family telly  ", "Family telly", "leading and trailing spaces are trimmed");
  expect_title("James's box", "James's box", "apostrophes are kept");
  expect_title("The \"big\" TV", "The \"big\" TV", "quotes are kept on the TV");
  expect_title("Zo\xc3\xab's telly", "Zo\xc3\xab's telly", "accented letters are kept");
  expect_title("TV \xf0\x9f\x93\xba room", "TV \xf0\x9f\x93\xba room", "emoji are kept");
  expect_title("Line\none", "Lineone", "a newline is removed");
  expect_title("Tab\there\x7f", "Tabhere", "control characters are removed");
  expect_title("Bad \xc3 byte", "Bad  byte", "a broken UTF-8 byte is removed");
  expect_title("Mum and Dad's big TV!", "Mum and Dad's big TV", "the cap is 20 characters");
  expect_title("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"
    "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9",
    "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"
    "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9",
    "the cap counts characters, not bytes");
  char out[UI_TITLE_TEXT_BYTES];
  const int count = ui_title_text_clean(
    "\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba"
    "\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba"
    "\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba"
    "\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba\xf0\x9f\x93\xba",
    out, sizeof out, LIMIT);
  if (count != 15 || strlen(out) != 60) {
    printf("FAIL 20 emoji stop at 15 whole emoji (63 bytes): %d, %zu bytes\n", count, strlen(out));
    failures++;
  }
}

static void check_network_names(void) {
  expect_network("James's box", "James's box", "network: apostrophes are kept");
  expect_network("The \"big\" TV", "The big TV", "network: quotes are removed");
  expect_network("Tom & Jerry <3", "Tom  Jerry 3", "network: XML marks are removed");
  expect_network("=Lounge", "Lounge", "network: a leading equals sign is removed");
  expect_network("# Den", "Den", "network: a leading hash is removed");
  expect_network("Lounge = TV", "Lounge = TV", "network: an equals sign inside is kept");
  expect_network("  Family telly  ", "Family telly", "network: spaces are trimmed");
  expect_network("TV \xf0\x9f\x93\xba", "TV \xf0\x9f\x93\xba", "network: emoji are kept");
  expect_network("\"\"<>&", "MightyBox", "network: an all-punctuation title falls back");
  expect_network("", "MightyBox", "network: an empty title falls back");
  expect_network("Line\nfriendly_name=x", "Linefriendly_name=x",
    "network: a newline cannot start a new config line");
}

int main(void) {
  check_titles();
  check_network_names();
  if (failures) return 1;
  printf("title text tests passed\n");
  return 0;
}
