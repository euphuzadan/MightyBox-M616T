// Second translation unit isolates the complete pairing, HID and reconnect state.
#include "bt_second.h"
#include "bt_service.h"
#define BT_PAD_PLAYER 2
#define bt_pad_init bt_second_init
#define bt_pad_owns bt_second_owns
#define bt_pad_pairing_busy bt_second_pairing_busy
#define bt_pad_restore bt_second_restore
#define bt_pad_is_command bt_second_is_command
#define bt_pad_command bt_second_command
#define bt_pad_publish bt_second_publish
#define bt_pad_stop_scan bt_second_stop_scan
#define bt_pad_security_event bt_second_security_event
#define bt_pad_hid_event bt_second_hid_event
#define bt_pad_is_open bt_second_is_open
#define bt_pad_is_busy bt_second_is_busy
#define bt_pad_claims_report bt_second_claims_report
#define bt_pad_report bt_second_report
#define bt_pad_note_remote_key bt_second_note_remote_key
#define bt_pad_tick bt_second_tick
#undef BT_PAD_BOND_FILE
#define BT_PAD_BOND_FILE "game-pad2.bond"
#undef BT_PAD_RAW_FILE
#define BT_PAD_RAW_FILE "pad2-reports.raw"
#undef BT_PAD_STATUS_FILE
#define BT_PAD_STATUS_FILE "pad2-status"
#undef BT_PAD_STATE_MESSAGE
#define BT_PAD_STATE_MESSAGE "two pad state "
#undef BT_PAD_FOUND_MESSAGE
#define BT_PAD_FOUND_MESSAGE "two pad found "
#include "bt_pad.c"
