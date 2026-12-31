#include "xbox_start.h"
#include <stdio.h>

int main(void) {
  const unsigned limit = 1u << BT_PAD_BUTTON_COUNT;
  for (unsigned b = 0; b < limit; ++b) {
    const unsigned x = xbox_shortcuts(0x045e, 0x0b13, b);
    const unsigned faces = b & 15u;
    const unsigned single_face = faces && !(faces & (faces - 1));
    const unsigned r3 = b & (1u << BT_PAD_R3);
    const unsigned l3 = b & (1u << BT_PAD_L3);
    const unsigned start = b & (1u << BT_PAD_START);
    const unsigned options = start && r3 && !l3 && !single_face;
    if ((x & 0xfffffu) != b ||
        xbox_shortcuts(0, 0x0b13, b) != b ||
        xbox_shortcuts(0x045e, 0, b) != b ||
        ((x >> 20) & 3u) != ((b >> BT_PAD_L3) & 3u) ||
        (x >> 22) != (r3 && single_face ? faces : 0u) ||
        !!xbox_options_pressed(x) != options) {
      fprintf(stderr, "Xbox shortcut mismatch for buttons %#x, got %#x\n", b, x);
      return 1;
    }
  }
  printf("%u button combinations passed\n", limit);
  return 0;
}
