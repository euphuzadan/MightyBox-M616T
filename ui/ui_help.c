#include <string.h>
#include "ui_internal.h"
#include "ui_kids.h"
#include "ui_playback.h"
#include "ui_tempo.h"

#define HELP_WIDTH ui_px(856)
#define HELP_INNER_WIDTH (HELP_WIDTH - 2 * HELP_PAD)
#define HELP_PAD ui_px(32)
#define HELP_KEYS_WIDTH ui_px(300)
#define HELP_LINE_HEIGHT ui_px(44)
#define HELP_LINES 12
#define HELP_KEYS 4
#define CHIP_HEIGHT ui_px(34)
#define CHIP_RADIUS ui_px(8)
#define CHIP_GLYPH_SIZE ui_px(18)
#define CHIP_DOT_SIZE ui_px(12)

#define KEY(text) {.label = text}
#define COLOUR_KEY(colour) {.dot = colour}
#define GLYPH_KEY(kind) {.glyph = kind}
#define PLAY_PAUSE_KEY {.glyph = UI_GLYPH_PLAY, .second_glyph = UI_GLYPH_PAUSE}
#define PAGE(name, heading, table) \
  [name] = {.title = heading, .lines = table, .count = sizeof table / sizeof table[0]}

struct help_key {
  const char *label;
  enum ui_glyph glyph;
  enum ui_glyph second_glyph;
  uint32_t dot;
};

struct help_line {
  struct help_key keys[HELP_KEYS];
  const char *action;
};

struct help_page {
  const char *title;
  const struct help_line *lines;
  int count;
};

#define POWER_LINE {{KEY("Power")}, "Standby. Volume and mute don't turn it on"}
#define EXIT_LINE {{KEY("Exit")}, NULL}
#define GUIDE_ACTION "Open the TV guide"
#define GUIDE_LINE {{KEY("Guide")}, GUIDE_ACTION}
#define RADIO_GUIDE_LINE {{KEY("Guide")}, "Open the Guide tab"}
#define TV_REMOTE_LINE {{KEY("TV remote")}, "Its arrows, OK and Back work here too"}
#define FAVOURITES_ACTION "Show favourites only, or all"
#define FAVOURITES_LINE {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, FAVOURITES_ACTION}
#define PAGE_LINE {{KEY("Ch +"), KEY("Ch −"), GLYPH_KEY(UI_GLYPH_REWIND), \
  GLYPH_KEY(UI_GLYPH_FAST_FORWARD)}, "Move a page at a time"}
#define SHORTCUT_LINE {{KEY("Netflix"), KEY("Apps")}, "Open the place set in Remote buttons"}
#define NUMBER_LINE {{KEY("123"), KEY("0–9")}, "Press 123, then a channel number"}

#define SKIP_ACTION "Back and forward by the skip length"
#define FASTER_ACTION "Play faster, in stereo: 1.25×, 1.5×, 1.75×, normal"
#define PLAYBACK_SUBTITLES_ACTION "Subtitles on or off, or audio choices"
#define TEXT_KEY_ACTION "Subtitles on or off"
#define LEAVE_KIDS_ACTION "Leave the kids menu"
#define LEAVE_LOCKED_KIDS_ACTION "Leave the kids menu, with the PIN"
#define DELETE_ACTION "Move to Deleted, or stop a recording in progress"

static const struct help_line stop_tv_line = {{KEY("Stop")}, "Stop TV"};
static const struct help_line back_to_tv_line = {{KEY("Back"), KEY("Exit")}, "Back to the TV"};
static const struct help_line exit_or_stop_line =
  {{KEY("Exit"), KEY("Stop")}, "Back to the TV, or stop TV"};
static const struct help_line delete_now_line =
  {{COLOUR_KEY(COLOUR_RECORD)}, "Delete, or stop a recording in progress"};
static const struct help_line yellow_or_text_line =
  {{COLOUR_KEY(COLOUR_KEY_YELLOW), KEY("Text")}, PLAYBACK_SUBTITLES_ACTION};
static const struct help_line exit_to_last_channel_line = {{KEY("Exit")}, "Watch the last channel"};

static const struct help_line menu_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose a section"},
  {{KEY("OK"), KEY("Right")}, "Open the section"},
  NUMBER_LINE,
  GUIDE_LINE,
  SHORTCUT_LINE,
  EXIT_LINE,
  TV_REMOTE_LINE,
  {{KEY("Mic")}, "Hold and speak to search or change channel"},
  POWER_LINE,
};

static const struct help_line menu_channels_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose a section"},
  {{KEY("OK"), KEY("Right")}, "Open the section"},
  FAVOURITES_LINE,
  NUMBER_LINE,
  GUIDE_LINE,
  SHORTCUT_LINE,
  EXIT_LINE,
  TV_REMOTE_LINE,
  {{KEY("Mic")}, "Hold and speak to search or change channel"},
  POWER_LINE,
};

static const struct help_line voice_lines[] = {
  {{KEY("Mic")}, "Hold, speak, then let go"},
  {{KEY("“ABC”"), KEY("“Channel 7”")}, "Change channel"},
  {{KEY("“Next channel”")}, "Up or down a channel"},
  {{KEY("“Watch The Chase”")}, "Watch a programme that's on now"},
  {{KEY("“Record Gruen”"), KEY("“Record this”")}, "Record, after you choose Record"},
  {{KEY("“Find Bluey”")}, "Search the guide and recordings"},
  {{KEY("“What's on”")}, "Show what's on this channel"},
  {{KEY("“What's on tonight”")}, "Open the guide at 7pm"},
  {{KEY("“Settings”"), KEY("“Wi-Fi”")}, "Open a page by its name"},
  {{KEY("“Pause”"), KEY("“Play”"), KEY("“Stop”")}, "Control what's playing"},
  {{KEY("“Subtitles on”"), KEY("“Volume up”")}, "Subtitles, TV volume or mute"},
};

static const struct help_line menu_recordings_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose a section"},
  {{KEY("OK"), KEY("Right")}, "Open your recordings"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Change the sort order"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Show unwatched only, or all"},
  NUMBER_LINE,
  GUIDE_LINE,
  SHORTCUT_LINE,
  EXIT_LINE,
  TV_REMOTE_LINE,
  POWER_LINE,
};

static const struct help_line channel_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the channels"},
  PAGE_LINE,
  {{KEY("OK"), KEY("Info")}, "Watch the channel, or show its details"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Show a second channel in a small picture"},
  FAVOURITES_LINE,
  {{COLOUR_KEY(COLOUR_RECORD)}, "Sleep timer, while the TV plays"},
  {{KEY("Record")}, "Record what's on now, then the series"},
  {{KEY("Left"), KEY("Back")}, "Back to the menu"},
  NUMBER_LINE,
  GUIDE_LINE,
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line live_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Ch +"), KEY("Ch −")}, "Change channel"},
  NUMBER_LINE,
  {{KEY("OK"), KEY("Info")}, "Show what's on. Info again for details"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW), KEY("Text")}, "Subtitles on or off, or audio choices"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Sleep timer"},
  {{PLAY_PAUSE_KEY}, "Pause, then play from there"},
  {{GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD), KEY("Left"), KEY("Right")},
    "Rewind, fast-forward, or skip"},
  {{KEY("Record")}, "Record this show, then the series"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN), KEY("OK"), KEY("\xe2\x80\xb9 \xe2\x80\xba"), KEY("Exit")},
    "Small picture: swap, focus, move or close"},
  {{KEY("Menu"), KEY("Back"), KEY("Exit"), KEY("Guide")},
    "Open the menu or TV guide, with the TV on"},
  {{KEY("Stop")}, "Stop the recording of this show, or stop TV"},
  POWER_LINE,
};

static const struct help_line playback_lines[] = {
  {{KEY("OK"), PLAY_PAUSE_KEY}, "Pause or play"},
  {{GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD)},
    "Rewind or fast-forward, faster each press"},
  {{KEY("Left"), KEY("Right")}, SKIP_ACTION},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, FASTER_ACTION},
  {{KEY("OK")}, "Skip an ad break, with Find ad breaks on"},
  {{KEY("Info")}, "Show how far through you are"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, PLAYBACK_SUBTITLES_ACTION},
  {{KEY("Text")}, TEXT_KEY_ACTION},
  {{KEY("Back"), KEY("Exit"), KEY("Stop")}, "Stop watching, back to the list"},
  {{KEY("Menu")}, "Open the menu"},
  GUIDE_LINE,
  {{KEY("123"), KEY("0–9")}, "Press 123, then a number for live TV"},
  POWER_LINE,
};

static const struct help_line guide_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Ch +"), KEY("Ch −")}, "Move one channel, or a page"},
  {{KEY("Left"), KEY("Right"), GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD)},
    "Earlier or later, or a day at a time"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Show earlier programmes, or go back to now"},
  {{KEY("Exit"), KEY("Guide"), COLOUR_KEY(COLOUR_KEY_GREEN)}, "Jump to now, or to 7pm tonight"},
  FAVOURITES_LINE,
  {{KEY("Text")}, "Search programmes and recordings"},
  {{KEY("OK"), KEY("Info")}, "Show details and choices"},
  {{KEY("Left"), KEY("OK")}, "Open this channel's programmes"},
  {{KEY("Record")}, "Record the show, or cancel it"},
  {{KEY("Back")}, "Back to the menu"},
  POWER_LINE,
};

static const struct help_line guide_channel_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the programmes"},
  {{KEY("OK")}, "Programme details"},
  {{KEY("Record")}, "Record this show, or cancel it"},
  {{GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD)}, "Previous or next day"},
  {{KEY("Ch +"), KEY("Ch −")}, "Previous or next channel"},
  {{KEY("Back")}, "Back to the Guide"},
  POWER_LINE,
};

static const struct help_line guide_details_lines[] = {
  {{KEY("Left"), KEY("Right")}, "Choose an option"},
  {{KEY("Left")}, "From the first option, close the details"},
  {{KEY("OK")}, "Do the chosen option"},
  {{KEY("OK")}, "On a Find on button, show a code to scan"},
  {{KEY("Record")}, "Record at once, or cancel"},
  {{KEY("Back"), KEY("Info")}, "Close the details"},
  POWER_LINE,
};

static const struct help_line recordings_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the list, or up to the tabs"},
  {{KEY("Left"), KEY("Right")}, "Switch between the tabs"},
  PAGE_LINE,
  {{KEY("OK")}, "Play, or open a folder"},
  {{KEY("Right")}, "Open a folder"},
  {{KEY("Info")}, "More choices"},
  {{COLOUR_KEY(COLOUR_RECORD)}, DELETE_ACTION},
  {{COLOUR_KEY(COLOUR_KEY_GREEN), COLOUR_KEY(COLOUR_KEY_YELLOW)},
    "Sort, or show unwatched only"},
  {{KEY("Text")}, "Search programmes and recordings"},
  {{KEY("Left"), KEY("Back")}, "Leave a folder, or back to the menu"},
  POWER_LINE,
};

static const struct help_line scheduled_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the list, or up to the tabs"},
  {{KEY("Left"), KEY("Right")}, "Switch between the tabs"},
  PAGE_LINE,
  {{KEY("OK")}, "Open a series, or see choices"},
  {{KEY("Right")}, "Open a series"},
  {{KEY("Info")}, "More choices"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Change the recording priority"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Add a word or a name to the " UI_WATCHLIST_NAME},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Pause or resume a series"},
  {{KEY("Left"), KEY("Back")}, "Leave a series, or back to the menu"},
  POWER_LINE,
};

static const struct help_line deleted_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the list, or up to the tabs"},
  {{KEY("Left"), KEY("Right")}, "Switch between the tabs"},
  PAGE_LINE,
  {{KEY("OK"), KEY("Info")}, "Restore the recording, or delete it now"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Delete it now, or empty Deleted from the tab"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Restore it, or restore all from the tab"},
  {{KEY("Left"), KEY("Back")}, "Back to the menu"},
  POWER_LINE,
};

static const struct help_line choice_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose an option"},
  {{KEY("OK")}, "Do the chosen option"},
  {{KEY("Left"), KEY("Back")}, "Close without doing anything"},
  POWER_LINE,
};

static const struct help_line series_option_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose an option"},
  {{KEY("Left"), KEY("Right")}, "Change it"},
  {{KEY("On")}, "Skip repeats, even of deleted episodes"},
  {{KEY("Off")}, "Record repeats too"},
  {{KEY("OK"), KEY("Back")}, "Save and close"},
  POWER_LINE,
};

static const struct help_line settings_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  PAGE_LINE,
  {{KEY("OK")}, "Open a group, or choose a setting"},
  {{KEY("Right")}, "Open a group or a page"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line set_hours_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose From or Until"},
  {{KEY("Left"), KEY("Right")}, "Change the time by 15 minutes"},
  {{KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line leave_locked_kids_lines[UI_KIDS_SEQUENCE_COUNT] = {
  [UI_KIDS_MENU_THREE_TIMES] = {{KEY("Menu \xc3\x97 3")}, LEAVE_LOCKED_KIDS_ACTION},
  [UI_KIDS_MENU_TEXT] = {{KEY("Menu"), KEY("Text"), KEY("Menu"), KEY("Text")},
    LEAVE_LOCKED_KIDS_ACTION},
  [UI_KIDS_MENU_TEXT_INFO] = {{KEY("Menu"), KEY("Text"), KEY("Info")},
    "Press them twice to leave Kids, with the PIN"},
  [UI_KIDS_ARROWS] = {{KEY("Arrows")}, "Leave Kids: see Buttons to leave Kids"},
};

static const struct help_line kids_row_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose a section"},
  {{KEY("OK")}, "Open the kids menu"},
  {{KEY("Back")}, LEAVE_KIDS_ACTION},
  {{KEY("Settings")}, "Choose what Kids shows, in Settings \xe2\x80\xba Kids"},
  NUMBER_LINE,
  GUIDE_LINE,
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line kids_settings_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  PAGE_LINE,
  {{KEY("OK")}, "Open a page, or choose a channel, series or game"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, LEAVE_LOCKED_KIDS_ACTION},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line kids_bedtime_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK")}, "Turn bedtime on or off"},
  {{KEY("Left"), KEY("Right")}, "Change the time by 15 minutes"},
  {{KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line kids_intro_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK")}, "Turn the intro or its music on or off"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line disk_space_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK")}, "Open or change a setting"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Delete all recordings, except protected ones"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line away_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK")}, "Turn Away from home on or off"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Sign out of Tailscale, when it is on"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line bluetooth_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK")}, "Pair the remote, or forget it"},
  {{COLOUR_KEY(COLOUR_RECORD), KEY("Left")},
    "Hold both on a Fetch remote to pair it"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line remote_buttons_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK"), KEY("Right")}, "Choose what the button opens"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Add a spare button from an infrared remote"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Remove a button you added"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line mcp_keys_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  PAGE_LINE,
  {{COLOUR_KEY(COLOUR_RECORD)}, "Remove the key of an app"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line game_pad_lines[] = {
  {{KEY("OK")}, "Pair a game pad, or the one you choose"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Pair a second game pad"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Swap Player 1 and Player 2"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Forget the chosen game pad"},
  {{KEY("Home")}, "On the game pad: connect it again"},
  {{KEY("Back")}, "Stop pairing, or go back one page"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line menu_title_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose what shows at the top left of the menu"},
  {{KEY("OK")}, "Use the title, type one, or open Fade to grey"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line status_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move up and down"},
  {{KEY("OK"), KEY("Right")}, "Show details"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Check again. On Network, test the speed"},
  {{KEY("Left"), KEY("Back")}, "Back one page"},
  {{KEY("Menu")}, "Open the menu"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line keyboard_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Left"), KEY("Right")}, "Move around the keys"},
  {{KEY("OK")}, "Type the chosen key"},
  {{KEY("123"), KEY("0–9")}, "Press 123, then type numbers"},
  {{KEY("Clear")}, "Delete the last character"},
  {{KEY("Back")}, "Stop typing and go back"},
  {{KEY("Mic")}, "Hold and speak to type the words"},
  {{KEY("Phone")}, "Type in the web app {address}"},
  {{KEY("Menu")}, "Open the menu"},
  POWER_LINE,
};

static const struct help_line search_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Left"), KEY("Right")}, "Move around the keys"},
  {{KEY("OK")}, "Type the key; results update as you type"},
  PAGE_LINE,
  {{COLOUR_KEY(COLOUR_KEY_GREEN), KEY("Done")}, "Move to the results"},
  {{KEY("Back")}, "Back to the keys, or close Search"},
  {{KEY("Mic")}, "Hold and speak to fill the search"},
  {{KEY("Phone")}, "Type in the web app {address}"},
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line games_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Choose a game"},
  PAGE_LINE,
  {{KEY("Left"), KEY("Right")}, "Switch to Your games and back"},
  {{KEY("OK")}, "Play"},
  {{KEY("Right")}, "Open a Freetvbox game"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Change the sort order"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Add games"},
  {{KEY("Left"), KEY("Back")}, "Back to the menu"},
  POWER_LINE,
};

static const struct help_line playing_game_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Left"), KEY("Right")}, "Move"},
  {{KEY("OK"), PLAY_PAUSE_KEY}, "Pause, or play again after a round"},
  {{KEY("OK"), KEY("Up")}, "Jump in Runner"},
  {{KEY("OK")}, "Swing, in Tennis"},
  {{KEY("OK")}, "Hit, in Mini golf"},
  {{KEY("Left"), KEY("Right")}, "Steer in Racer"},
  {{KEY("Up"), KEY("OK"), KEY("Down")}, "Shift up or down in Racer"},
  {{KEY("Back"), KEY("Menu")}, "Pause, then Resume, Restart or Quit"},
  {{KEY("Text")}, "Music on or off, in Freetvbox games"},
  {{KEY("Exit")}, "Quit now, keeping your place"},
  POWER_LINE,
};

static const struct help_line radio_guide_line = RADIO_GUIDE_LINE;
static const struct help_line choose_favourites_line =
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Choose favourites"};

static const struct help_line radio_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the stations"},
  PAGE_LINE,
  {{KEY("OK")}, "Play the station"},
  {{KEY("Up")}, "From the first station, choose a tab"},
  FAVOURITES_LINE,
  {{COLOUR_KEY(COLOUR_RECORD)}, "Sleep timer, while a station plays"},
  {{KEY("Left"), KEY("Back")}, "Back to the menu"},
  NUMBER_LINE,
  GUIDE_LINE,
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line stream_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Ch +"), KEY("Ch −")}, "Change channel"},
  NUMBER_LINE,
  {{KEY("OK"), KEY("Info")}, "Show the channel details"},
  {{KEY("OK")}, "On a locked channel, type the PIN"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Sleep timer"},
  {{KEY("Menu"), KEY("Back"), KEY("Exit")}, "Open the menu, with the TV still on"},
  {{KEY("Stop")}, "Stop TV"},
  GUIDE_LINE,
  POWER_LINE,
};

static const struct help_line listening_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Ch +"), KEY("Ch −")}, "Change station"},
  NUMBER_LINE,
  {{KEY("OK"), KEY("Info")}, "Show the station details"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Sleep timer"},
  {{KEY("Menu"), KEY("Back"), KEY("Exit")}, "Open the menu, with the station still on"},
  {{KEY("Stop")}, "Stop radio"},
  GUIDE_LINE,
  POWER_LINE,
};

static const struct help_line radio_guide_lines[] = {
  {{KEY("Up"), KEY("Down"), KEY("Ch +"), KEY("Ch −")}, "Move one station, or a page"},
  {{KEY("Left"), KEY("Right"), GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD)},
    "Earlier or later, or a day at a time"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Show earlier programmes, or go back to now"},
  {{KEY("Guide")}, "Jump back to now"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Jump to 7pm tonight"},
  FAVOURITES_LINE,
  {{KEY("OK"), KEY("Info")}, "Show details"},
  {{KEY("Up")}, "From the first station, choose a tab"},
  {{KEY("Back")}, "Back to the menu"},
  POWER_LINE,
};

static const struct help_line your_media_lines[] = {
  {{KEY("Up"), KEY("Down")}, "Move through the list"},
  PAGE_LINE,
  {{KEY("OK")}, "Open a folder, or play a file"},
  {{KEY("Info")}, "Play all or shuffle a folder"},
  {{COLOUR_KEY(COLOUR_KEY_GREEN)}, "Scan again, or change the sort order"},
  {{COLOUR_KEY(COLOUR_RECORD)}, "Remove a device not on the network"},
  {{KEY("Left"), KEY("Back")}, "Back one folder, or to the menu"},
  GUIDE_LINE,
  EXIT_LINE,
  POWER_LINE,
};

static const struct help_line file_lines[] = {
  {{KEY("OK"), PLAY_PAUSE_KEY}, "Pause or play"},
  {{KEY("Left"), KEY("Right")}, SKIP_ACTION},
  {{KEY("Info")}, "Show how far through you are"},
  {{COLOUR_KEY(COLOUR_KEY_YELLOW)}, "Subtitles and audio choices"},
  {{KEY("Text")}, "Subtitles on or off"},
  {{KEY("Back"), KEY("Exit"), KEY("Stop")}, "Stop watching, back to the list"},
  {{KEY("Menu")}, "Open the menu"},
  GUIDE_LINE,
  POWER_LINE,
};

static const struct help_line music_lines[] = {
  {{KEY("OK"), PLAY_PAUSE_KEY}, "Pause or play"},
  {{GLYPH_KEY(UI_GLYPH_REWIND), GLYPH_KEY(UI_GLYPH_FAST_FORWARD)}, "Previous track, next track"},
  {{KEY("Left"), KEY("Right")}, SKIP_ACTION},
  {{KEY("Info")}, "Show how far through you are"},
  {{KEY("Back"), KEY("Exit"), KEY("Stop")}, "Stop the music, back to the list"},
  {{KEY("Menu")}, "Open the menu"},
  GUIDE_LINE,
  POWER_LINE,
};

static const struct help_line photo_lines[] = {
  {{KEY("OK"), PLAY_PAUSE_KEY}, "Pause or play the slideshow"},
  {{KEY("Left"), KEY("Right")}, "Previous photo, next photo"},
  {{KEY("Info")}, "Time for each photo, order and repeat"},
  {{KEY("Back"), KEY("Exit"), KEY("Stop")}, "Stop, back to the photos"},
  {{KEY("Menu")}, "Open the menu"},
  POWER_LINE,
};

static const struct help_page pages[UI_HELP_PAGE_COUNT] = {
  PAGE(UI_HELP_MENU, "Menu", menu_lines),
  PAGE(UI_HELP_MENU_RECORDINGS, "Menu", menu_recordings_lines),
  PAGE(UI_HELP_MENU_CHANNELS, "Menu", menu_channels_lines),
  PAGE(UI_HELP_CHANNELS, "Live TV", channel_lines),
  PAGE(UI_HELP_WATCHING_LIVE, "Watching TV", live_lines),
  PAGE(UI_HELP_WATCHING_RECORDING, "Watching a recording", playback_lines),
  PAGE(UI_HELP_GUIDE, "TV guide", guide_lines),
  PAGE(UI_HELP_GUIDE_DETAILS, "Show details", guide_details_lines),
  PAGE(UI_HELP_GUIDE_CHANNEL, "Channel guide", guide_channel_lines),
  PAGE(UI_HELP_RECORDINGS, "Recordings", recordings_lines),
  PAGE(UI_HELP_SCHEDULED, "Scheduled", scheduled_lines),
  PAGE(UI_HELP_DELETED, "Deleted", deleted_lines),
  PAGE(UI_HELP_CHOICES, "Choices", choice_lines),
  PAGE(UI_HELP_SERIES_OPTIONS, "Series options", series_option_lines),
  PAGE(UI_HELP_SETTINGS, "Settings", settings_lines),
  PAGE(UI_HELP_STATUS, "Status", status_lines),
  PAGE(UI_HELP_KEYBOARD, "Typing", keyboard_lines),
  PAGE(UI_HELP_SEARCH, "Search", search_lines),
  PAGE(UI_HELP_BLUETOOTH, "Fetch Bluetooth remote", bluetooth_lines),
  PAGE(UI_HELP_REMOTE_BUTTONS, "Remote buttons", remote_buttons_lines),
  PAGE(UI_HELP_MENU_TITLE, "Menu title", menu_title_lines),
  PAGE(UI_HELP_VOICE, "Voice search", voice_lines),
  PAGE(UI_HELP_GAMES, "Games", games_lines),
  PAGE(UI_HELP_PLAYING_GAME, "Playing a game", playing_game_lines),
  PAGE(UI_HELP_AWAY, "Away from home", away_lines),
  PAGE(UI_HELP_RADIO, "Radio", radio_lines),
  PAGE(UI_HELP_RADIO_GUIDE, "Guide", radio_guide_lines),
  PAGE(UI_HELP_WATCHING_STREAM, "Watching an internet stream", stream_lines),
  PAGE(UI_HELP_LISTENING, "Listening to radio", listening_lines),
  PAGE(UI_HELP_GAME_PAD, "Game pad", game_pad_lines),
  PAGE(UI_HELP_SET_HOURS, "Set hours", set_hours_lines),
  PAGE(UI_HELP_DISK_SPACE, "Disk space", disk_space_lines),
  PAGE(UI_HELP_YOUR_MEDIA, "Your media", your_media_lines),
  PAGE(UI_HELP_WATCHING_FILE, "Watching a video", file_lines),
  PAGE(UI_HELP_MUSIC, "Playing music", music_lines),
  PAGE(UI_HELP_PHOTOS, "Watching photos", photo_lines),
  PAGE(UI_HELP_KIDS_ROW, "Kids", kids_row_lines),
  PAGE(UI_HELP_KIDS_SETTINGS, "Kids settings", kids_settings_lines),
  PAGE(UI_HELP_KIDS_BEDTIME, "Bedtime", kids_bedtime_lines),
  PAGE(UI_HELP_KIDS_INTRO, "Intro", kids_intro_lines),
  PAGE(UI_HELP_MCP_KEYS, "Keys", mcp_keys_lines),
};

static lv_obj_t *backdrop;
static lv_obj_t *card;
static lv_obj_t *title;
static lv_obj_t *rows[HELP_LINES];
static lv_obj_t *row_keys[HELP_LINES];
static lv_obj_t *row_actions[HELP_LINES];
static lv_obj_t *row_flows[HELP_LINES];
static int action_width[HELP_LINES];

static void build_rows(void);
static int row_fits(int index);
static int list_lines(enum ui_help_page page, int tv_behind_menu, const struct help_line **out);
static int add_line(const struct help_line **out, int count, const struct help_line *line);
static int has_exit_line(const struct help_page *page);
static const struct help_line *shown_line(const struct help_line *line, int tv_behind_menu,
  int in_rail);
static void fill_row(int index, const struct help_line *line);
static void set_action(int index, const char *action);
static void build_chip(lv_obj_t *parent, const struct help_key *key);
static void add_chip_glyph(lv_obj_t *chip, enum ui_glyph kind);
static lv_obj_t *flex_row(lv_obj_t *parent, int gap);

static lv_obj_t *help_screen;
static struct help_line skip_line;
static int dropped_lines;

lv_obj_t *ui_help_create(lv_obj_t *screen) {
  help_screen = screen;
  backdrop = ui_modal_tint(screen);
  card = ui_card(backdrop, HELP_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, HELP_PAD, 0);
  lv_obj_set_style_pad_top(card, HELP_PAD - ui_px(4), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_center(card);
  title = ui_text(card, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_obj_set_style_pad_bottom(title, ui_px(12), 0);
  build_rows();
  lv_obj_t *footer = ui_text(card, ui_fonts.meta, COLOUR_TEXT_3, "Press any button to close");
  lv_obj_set_style_pad_top(footer, ui_px(14), 0);
  return backdrop;
}

void ui_help_show(enum ui_help_page page, int tv_behind_menu) {
  const struct help_page *shown = &pages[page];
  const struct help_line *lines[HELP_LINES];
  const int count = list_lines(page, tv_behind_menu, lines);
  lv_label_set_text(title, shown->title);
  for (int i = 0; i < HELP_LINES; i++) {
    if (i < count) fill_row(i, lines[i]);
    else lv_obj_add_flag(rows[i], LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_t *layer = ui_search_showing() || ui_game_load_showing() ? lv_layer_top() : help_screen;
  if (lv_obj_get_parent(backdrop) != layer) lv_obj_set_parent(backdrop, layer);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
}

void ui_help_hide(void) {
  if (backdrop) lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_help_showing(void) {
  return backdrop && !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_help_fits(void) {
  lv_obj_update_layout(card);
  for (int i = 0; i < HELP_LINES; i++) {
    if (!lv_obj_has_flag(rows[i], LV_OBJ_FLAG_HIDDEN) && !row_fits(i)) return 0;
  }
  return !dropped_lines;
}

static int row_fits(int index) {
  const lv_obj_t *keys = row_keys[index];
  if (lv_obj_get_scroll_right(row_keys[index]) > 0 || !lv_obj_get_child_count(keys)) return 0;
  return lv_obj_has_flag(row_actions[index], LV_OBJ_FLAG_HIDDEN) ||
    action_width[index] <= lv_obj_get_width(row_actions[index]);
}

static int list_lines(enum ui_help_page page, int tv_behind_menu, const struct help_line **out) {
  const struct help_page *shown = &pages[page];
  dropped_lines = 0;
  const int in_rail = page == UI_HELP_MENU || page == UI_HELP_MENU_RECORDINGS ||
    page == UI_HELP_MENU_CHANNELS;
  int count = 0;
  for (int i = 0; i < shown->count - 1; i++) {
    count = add_line(out, count, shown_line(&shown->lines[i], tv_behind_menu, in_rail));
  }
  if (tv_behind_menu && in_rail) count = add_line(out, count, &back_to_tv_line);
  const struct help_line *last = &shown->lines[shown->count - 1];
  const int stops = tv_behind_menu && (in_rail || !has_exit_line(shown));
  const int stop_goes_last = page == UI_HELP_VOICE;
  if (stops && !stop_goes_last) count = add_line(out, count, &stop_tv_line);
  count = add_line(out, count, last);
  return stops && stop_goes_last ? add_line(out, count, &stop_tv_line) : count;
}

static int has_exit_line(const struct help_page *page) {
  for (int i = 0; i < page->count; i++) if (!page->lines[i].action) return 1;
  return 0;
}

static const struct help_line *shown_line(const struct help_line *line, int tv_behind_menu,
  int in_rail) {
  if (line->action && !strcmp(line->action, DELETE_ACTION)) {
    return ui_recordings_keep_deleted() ? line : &delete_now_line;
  }
  if (line->action && !strcmp(line->action, SKIP_ACTION)) {
    skip_line = (struct help_line){{KEY("Left"), KEY("Right")}, ui_skip_help()};
    return &skip_line;
  }
  if (line->action && !strncmp(line->action, LEAVE_KIDS_ACTION, strlen(LEAVE_KIDS_ACTION))) {
    const int only_locked = !strcmp(line->action, LEAVE_LOCKED_KIDS_ACTION);
    return ui_kids_rules()->locked ? &leave_locked_kids_lines[ui_kids_rules()->buttons]
      : only_locked ? NULL : line;
  }
  if (line->action && !strcmp(line->action, GUIDE_ACTION) && ui_guide_key_opens_radio()) {
    return &radio_guide_line;
  }
  if (line->action && !strcmp(line->action, FAVOURITES_ACTION)) {
    return ui_kind_favourites_count(ui_favourites_kind()) ? line : &choose_favourites_line;
  }
  if (line->action && !strcmp(line->action, FASTER_ACTION)) {
    return ui_tempo_offered() ? line : NULL;
  }
  if (line->action && !strcmp(line->action, TEXT_KEY_ACTION)) {
    return ui_tempo_offered() ? NULL : line;
  }
  if (line->action && ui_tempo_offered() && !strcmp(line->action, PLAYBACK_SUBTITLES_ACTION)) {
    return &yellow_or_text_line;
  }
  if (line->action) return line;
  if (tv_behind_menu && in_rail) return NULL;
  if (tv_behind_menu) return &exit_or_stop_line;
  return ui_exit_leaves_menu() ? &exit_to_last_channel_line : NULL;
}

static int add_line(const struct help_line **out, int count, const struct help_line *line) {
  if (!line) return count;
  if (count >= HELP_LINES) {
    dropped_lines++;
    return count;
  }
  out[count] = line;
  return count + 1;
}

static void build_rows(void) {
  for (int i = 0; i < HELP_LINES; i++) {
    rows[i] = flex_row(card, 0);
    lv_obj_set_size(rows[i], HELP_INNER_WIDTH, HELP_LINE_HEIGHT);
    row_keys[i] = flex_row(rows[i], ui_px(8));
    lv_obj_set_size(row_keys[i], HELP_KEYS_WIDTH, HELP_LINE_HEIGHT);
    row_actions[i] = ui_text(rows[i], ui_fonts.body, COLOUR_TEXT_1, "");
    lv_obj_set_width(row_actions[i], HELP_INNER_WIDTH - HELP_KEYS_WIDTH);
    lv_label_set_long_mode(row_actions[i], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(row_actions[i], lv_font_get_line_height(lv_obj_get_style_text_font(row_actions[i], 0)));
    row_flows[i] = ui_web_text_create(rows[i], ui_fonts.body, COLOUR_TEXT_1,
      HELP_INNER_WIDTH - HELP_KEYS_WIDTH);
    lv_obj_add_flag(row_flows[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void fill_row(int index, const struct help_line *line) {
  lv_obj_clean(row_keys[index]);
  for (int i = 0; i < HELP_KEYS; i++) {
    const struct help_key *key = &line->keys[i];
    if (key->label || key->dot || key->glyph != UI_GLYPH_NONE) build_chip(row_keys[index], key);
  }
  const int has_address = strstr(line->action, "{address}") != NULL;
  if (has_address) ui_web_text_set(row_flows[index], line->action);
  else set_action(index, line->action);
  if (has_address) lv_obj_add_flag(row_actions[index], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(row_actions[index], LV_OBJ_FLAG_HIDDEN);
  if (has_address) lv_obj_remove_flag(row_flows[index], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(row_flows[index], LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(rows[index], LV_OBJ_FLAG_HIDDEN);
}

static void set_action(int index, const char *action) {
  lv_point_t size;
  lv_text_get_size(&size, action, ui_fonts.body, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  action_width[index] = size.x;
  lv_label_set_text(row_actions[index], action);
}

static void build_chip(lv_obj_t *parent, const struct help_key *key) {
  lv_obj_t *chip = flex_row(parent, ui_px(8));
  lv_obj_set_size(chip, LV_SIZE_CONTENT, CHIP_HEIGHT);
  lv_obj_set_style_bg_color(chip, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(chip, CHIP_RADIUS, 0);
  lv_obj_set_style_pad_hor(chip, ui_px(12), 0);
  if (key->dot) {
    lv_obj_t *dot = lv_obj_create(chip);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, CHIP_DOT_SIZE, CHIP_DOT_SIZE);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(key->dot), 0);
  }
  add_chip_glyph(chip, key->glyph);
  add_chip_glyph(chip, key->second_glyph);
  if (key->label) ui_text(chip, ui_fonts.meta, COLOUR_TEXT_1, key->label);
}

static void add_chip_glyph(lv_obj_t *chip, enum ui_glyph kind) {
  if (kind == UI_GLYPH_NONE) return;
  lv_obj_t *glyph = ui_glyph_create(chip, CHIP_GLYPH_SIZE);
  ui_glyph_set(glyph, kind, 0);
}

static lv_obj_t *flex_row(lv_obj_t *parent, int gap) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, gap, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  return row;
}
