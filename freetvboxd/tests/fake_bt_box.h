#ifndef FREETVBOX_FAKE_BT_BOX_H
#define FREETVBOX_FAKE_BT_BOX_H

int bsa_sizes_fit(enum bsa_part part) {
  return part >= BSA_PART_CORE;
}

void bt_audio_init(const char *run, const char *data) {
  (void)run;
  (void)data;
}

int bt_audio_is_command(const char *command) {
  return !strncmp(command, "audio-", 6);
}

void bt_audio_command(const char *command, int ready) {
  (void)command;
  (void)ready;
}

int bt_audio_owns_address(const uint8_t address[BT_ADDRESS_BYTES]) {
  return !address;
}

uint8_t UIPC_Open(uint8_t channel, bsa_report_fn *callback) {
  (void)channel;
  return callback != NULL;
}

void GKI_freebuf(void *buffer) {
  (void)buffer;
}

#endif
