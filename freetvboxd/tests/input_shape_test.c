#include <stdio.h>
#include <string.h>
#include "input_shape.h"
#include "remote.h"

static int failures;

static void expect(int holds, const char *what) {
  if (holds) return;
  failures++;
  printf("input shape: failed: %s\n", what);
}

static void expect_text(const uint32_t event[INPUT_SHAPE_WORDS], const char *wanted) {
  char text[INPUT_SHAPE_TEXT];
  input_shape_text(event, text, sizeof text);
  expect(!strcmp(text, wanted), text);
}

static int button_reads;
static int maker_prints = -1;
static int printed_while_read;

static int fake_button(void) {
  button_reads++;
  printed_while_read |= maker_prints;
  return 0x10ef4664;
}

static void expect_remote(uint32_t raw, const char *wanted) {
  char text[INPUT_REMOTE_TEXT];
  input_remote_text(raw, text, sizeof text);
  expect(!strcmp(text, wanted), text);
}

static void test_no_answer(void) {
  struct input_notes notes = {0};
  int logged = 0;
  int asked = 0;
  for (int i = 0; i < 1000; i++) {
    asked += input_wants_raw_button(&notes, INPUT_TIMED_OUT, 0, 1);
    logged += input_result_is_new(&notes, INPUT_TIMED_OUT, 0);
  }
  expect(!asked && !logged, "a second without a button writes nothing");
}

static void test_unknown_buttons(void) {
  struct input_notes notes = {0};
  int logged = 0;
  int asked = 0;
  for (int i = 0; i < 50; i++) {
    asked += input_wants_raw_button(&notes, INPUT_NOT_TRANSLATED, 0, 0);
    logged += input_result_is_new(&notes, INPUT_NOT_TRANSLATED, 0);
  }
  expect(logged == INPUT_NOTES, "the notes on unknown buttons stop");
  expect(asked == INPUT_NOTES, "each note has its remote, and the reads stop with the notes");
  expect(input_wants_raw_button(&notes, INPUT_NOT_TRANSLATED, 0, 1), "another remote still works");
  expect(!input_wants_raw_button(&(struct input_notes){0}, INPUT_NOT_TRANSLATED, 1, 1) &&
    !input_result_is_new(&(struct input_notes){0}, INPUT_NOT_TRANSLATED, 1),
    "an interrupted wait is no button");
  expect(input_result_is_new(&notes, -7, 0) && !input_result_is_new(&notes, -7, 0),
    "another result is noted once");
}

static void test_remote_without_its_button(void) {
  expect_remote(0x10ef4664, "4664");
  expect_remote(0x01fe4040, "4040");
  expect_remote(0x00080433, "unknown");
  expect_remote(0, "none");
}

static void test_read_without_print(void) {
  expect(input_read_unprinted(fake_button, &maker_prints) == 0x10ef4664, "the button is read");
  expect(!printed_while_read && maker_prints == -1, "the maker's line with the button is off");
  expect(input_read_unprinted(fake_button, NULL) == 0x10ef4664 && button_reads == 2,
    "a library without the switch is read too");
}

static void expect_places(const uint32_t *event, int kind, int is_of_tv, const char *what) {
  expect(input_shape_of_tv(event[kind], event[kind + 1]) == is_of_tv, what);
  expect(!is_of_tv || !input_shape_known(event[kind], event[kind + 1]),
    "an event of the TV is no button");
}

static void expect_layout(const uint32_t *event, int kind, int corrected, int wanted_kind) {
  struct maker_event_layout layout = {MAKER_MOVED, kind, kind + 1, kind + 2};
  expect(input_shape_correct_layout(event, &layout) == corrected, "a wrong layout is corrected");
  expect(layout.kind == wanted_kind && layout.code == wanted_kind + 1 &&
    layout.raw == wanted_kind + 2, "the places are the ones that the event proves");
}

static void test_events_of_the_tv(void) {
  static const uint32_t events[][INPUT_SHAPE_WORDS] = {
    {0, 0, 0x7f, 0x64}, {0, 0, 0x7e, 0x64}, {0xb5f4fcb9, 0x64, 0x100, 0x2f},
    {0xb5f4fcb9, 0x64, 0x100, 0x2f, 0x10000},
  };
  for (size_t i = 0; i < sizeof events / sizeof events[0]; i++) {
    expect_places(events[i], 2, 1, "the words of the log fit the usual places");
    expect_places(events[i], 3, 0, "the words of the log fit no places one word later");
    expect_layout(events[i], 2, 0, 2);
    expect_layout(events[i], 3, 1, 2);
    uint32_t moved[INPUT_SHAPE_WORDS] = {0};
    memcpy(moved + 1, events[i], sizeof moved - sizeof moved[0]);
    expect_places(moved, 3, 1, "moved words fit the moved places");
    expect_places(moved, 2, 0, "moved words do not fit the usual places");
    expect_layout(moved, 3, 0, 3);
  }
  expect_layout((uint32_t[INPUT_SHAPE_WORDS]){0, 0, 0, 0xc200, 0x10c24664}, 2, 0, 2);
  expect(!input_shape_of_tv(0, 0xc400) && !input_shape_of_tv(2, 0x2f), "a button is not of the TV");
}

struct input_event {
  uint32_t kind;
  uint32_t code;
  uint32_t raw;
};

static int hotplugs_of(const struct input_event *events, int count) {
  int hotplugs = 0;
  for (int i = 0; i < count; i++) {
    hotplugs += input_shape_tv_connected(events[i].kind, events[i].code, events[i].raw);
  }
  return hotplugs;
}

static void test_hotplug_only_when_connected(void) {
  static const uint32_t codes[] = {0x2f, 0x31};
  for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++) {
    const struct input_event drop[] = {
      {0x7f, 0x64, 0}, {0x100, codes[i], 0}, {0x7e, 0x64, 0}, {0x100, codes[i], 0x10000},
    };
    expect(hotplugs_of(drop, 2) == 0, "a removed cable is no hotplug");
    expect(hotplugs_of(drop + 2, 2) == 1, "a connected cable is one hotplug");
    expect(hotplugs_of(drop, 4) == 1, "a short drop is one hotplug, at its end");
    expect(hotplugs_of(drop + 3, 1) == 1, "the connected status alone is a hotplug");
    const struct input_event protected_link = {0x100, codes[i], 0x40000};
    expect(!hotplugs_of(&protected_link, 1), "another status is no hotplug");
  }
  static const struct input_event others[] = {
    {0x100, 0x37, 0}, {0x100, 1, 0}, {0x100, 0x2f, 0x3010000}, {0, 0x31, 0x10314664},
  };
  expect(hotplugs_of(others, 4) == 0, "other events are no hotplug");
}

static int buttons_during_set_up(const struct input_event *event) {
  struct remote_signal signal;
  while (remote_pop_signal(&signal)) {}
  remote_learning_start();
  if (!input_shape_no_button(event->kind, event->code)) {
    remote_push_input(event->code, event->raw, event->kind == 2);
  }
  int buttons = 0;
  while (remote_pop_signal(&signal)) buttons++;
  remote_learning_cancel();
  return buttons;
}

static void test_no_button_from_the_system(void) {
  static const struct input_event system[] = {
    {0x100, 0x31, 0x10000}, {0x100, 0x31, 0}, {0x100, 0x2f, 0x10000}, {0x100, 0x37, 0},
    {0x100, 0, 0}, {0x100, 1, 0}, {0x100, 3, 0}, {0x7e, 0x64, 0}, {0x7f, 0x64, 0},
  };
  for (size_t i = 0; i < sizeof system / sizeof system[0]; i++) {
    expect(!buttons_during_set_up(&system[i]), "an event of the system is no button in a set-up");
  }
  expect(buttons_during_set_up(&(struct input_event){0, 0xc400, 0x10c44664}) == 1 &&
    buttons_during_set_up(&(struct input_event){2, 0x31, 0x10314664}) == 1 &&
    buttons_during_set_up(&(struct input_event){0, 0x64, 0}) == 1,
    "a press and a repeat are buttons in a set-up");
}

int main(void) {
  test_hotplug_only_when_connected();
  test_no_button_from_the_system();
  test_events_of_the_tv();
  expect(input_read_unprinted(NULL, &maker_prints) == 0 && maker_prints == -1,
    "a library without the function gives no button");

  test_no_answer();
  test_unknown_buttons();
  test_remote_without_its_button();
  test_read_without_print();
  expect(input_shape_known(0, 0xc400) && input_shape_known(1, 0xc400) &&
    input_shape_known(2, 0x2f), "a press, a release and a repeat are known");
  expect(!input_shape_known(0xc400, 0x10c44664), "words in other places are odd");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 1, 0, 0xc400, 0x10c44664}, "7,9,1,0,c400,10c44664,0,0");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 1, 0, 0x0433}, "digit");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 0x04330000}, "digit");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 0x3304}, "digit");
  printf("input shape: %s\n", failures ? "FAILED" : "all passed");
  return failures != 0;
}
