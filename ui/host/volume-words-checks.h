static void hear_volume(const char *words, enum tv_volume_answer answer) {
  ui_voice_hide();
  box_volume_answer = TV_VOLUME_WAITING;
  kids_hear(VOICE_EVENT_WORKING, "");
  kids_hear(VOICE_EVENT_TEXT, words);
  expect(ui_voice_busy() && !words_shown("TV mute"),
    "volume words: a spinner until the TV answered");
  box_volume_answer = answer;
  voice_actions_apply(&(struct voice_sources){0}, 0);
  run_for(100);
}

static void check_volume_words(lv_display_t *display, const char *directory) {
  hear_volume("Mute.", TV_VOLUME_REFUSED);
  expect(words_shown("No volume by voice on this TV") && !words_shown("TV mute"),
    "volume words: a refusal is told");
  capture(display, directory, "05b1-voice-tv-refuses");
  hear_volume("Mute.", TV_VOLUME_NOT_REFUSED);
  expect(words_shown("TV mute"), "volume words: the TV took the key");
  capture(display, directory, "05b2-voice-tv-mute");
  box_volume_answer = TV_VOLUME_REFUSED;
  voice_actions_apply(&(struct voice_sources){0}, 0);
  run_for(100);
  expect(words_shown("No volume by voice on this TV"),
    "volume words: a late refusal replaces the words");
  hear_volume("Volume up", TV_VOLUME_NOT_REACHED);
  expect(words_shown("TV volume unavailable"), "volume words: the TV did not answer");
  hear_volume("Unmute the TV", TV_VOLUME_REFUSED);
  expect(words_shown("No volume by voice on this TV"), "volume words: unmute is refused as well");
  const unsigned presses = box_volume_presses;
  hear_volume("Unmute the TV", TV_VOLUME_NOT_REFUSED);
  expect(box_volume_presses == presses + 1, "volume words: unmute presses the mute key once");
  expect(words_shown("TV unmute"), "volume words: unmute shows as the person said it");
  capture(display, directory, "05b3-voice-unmute");
  ui_voice_hide();
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
}

static int capture_volume_words(lv_display_t *display, const char *directory) {
  live_info_tune(10);
  run_for(7000);
  check_volume_words(display, directory);
  return failures != 0;
}
