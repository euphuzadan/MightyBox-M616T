#pragma once
#include "bt_pad_report.h"

// Keep private shortcuts on the held-button stream, outside native HID state.
static inline uint32_t xbox_shortcuts(unsigned vendor, unsigned product, uint32_t buttons) {
  if (vendor != 0x045e || product != 0x0b13) return buttons;
  if (buttons & (1u << BT_PAD_L3)) buttons |= 1u << 20;
  if (buttons & (1u << BT_PAD_R3)) {
    buttons |= 1u << 21;
    const uint32_t faces = (1u << BT_PAD_SOUTH) | (1u << BT_PAD_EAST)
      | (1u << BT_PAD_WEST) | (1u << BT_PAD_NORTH);
    switch (buttons & faces) {
      case 1u << BT_PAD_SOUTH: buttons |= 1u << 22; break;
      case 1u << BT_PAD_EAST:  buttons |= 1u << 23; break;
      case 1u << BT_PAD_WEST:  buttons |= 1u << 24; break;
      case 1u << BT_PAD_NORTH: buttons |= 1u << 25; break;
    }
  }
  return buttons;
}

static inline int xbox_options_pressed(uint32_t buttons) {
  return (buttons & 0x03f00000u) == (1u << 21) && (buttons & (1u << BT_PAD_START));
}
