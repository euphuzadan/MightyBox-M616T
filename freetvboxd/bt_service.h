#ifndef FREETVBOX_BT_SERVICE_H
#define FREETVBOX_BT_SERVICE_H

#define BT_PROGRAM_NAME "freetvbox-bt"
#define BT_RUN_DIRECTORY "/tmp/freetvbox-bt"
#define BT_DATA_DIRECTORY "/tmp/sda1/freetvbox/bluetooth"
#define BT_CONTROL_SOCKET "control.sock"
#define BT_UI_SOCKET "ui.sock"
#define BT_MESSAGE_BYTES 256
#define BT_PAD_BUTTONS_MESSAGE "pad buttons="
#define BT_PAD_STATE_MESSAGE "pad state "
#define BT_PAD_FOUND_MESSAGE "pad found "
#define BT_PAD_SAVED_MESSAGE "pad saved "
#define BT_PAD_KEY_SOURCE "pad"
#define BT_AUDIO_SOCKET "audio.sock"
#define BT_AUDIO_STATUS_FILE "audio-status"
#define BT_AUDIO_FLAG_FILE "headphones-spike"
#define BT_AUDIO_RATE 48000
#define BT_PAD_FLAG_FILE "pad-spike"
#define BT_PAD_BOND_FILE "game-pad.bond"
#define BT_PAD_SECOND_BOND_FILE "game-pad-2.bond"
#define BT_PAD_SWAPPED_FILE "game-pads-swapped"
#define BT_PAD_STATUS_FILE "pad-status"
#define BT_PAD_RAW_FILE "pad-reports.raw"
#define BT_AUDIO_CHANNELS 2
#define BT_AUDIO_PACKET_BYTES 3840

int bt_service_main(int argc, char **argv);

#endif
