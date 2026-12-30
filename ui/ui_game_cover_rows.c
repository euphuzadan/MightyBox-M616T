#include "ui_game_cover_rows.h"

#if defined(__arm__)
#pragma GCC target("fpu=neon")
#include <sys/auxv.h>
#define HWCAP_WITH_NEON (1UL << 12)
#endif
#if defined(__arm__) || defined(__ARM_NEON)
#include <arm_neon.h>
#define WIDE 8
#define PREFETCH_PIXELS 80

static int has_neon(void);
static int paint_wide(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look);
static int copy_wide(uint32_t *out, const uint32_t *in, int count, uint32_t bits);
static uint8x8_t mix_wide(uint8x8_t below, uint8x8_t above, uint8x8_t share);
static uint8x8_t part_wide(uint8x8_t share, uint8x8_t whole);
#endif

#define LANES 0xff00ffU
#define HALVES 0x800080U

static uint32_t mix_lanes(uint32_t below, uint32_t above, uint32_t share);

void cover_row_paint(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look) {
  int done = 0;
#if defined(__arm__) || defined(__ARM_NEON)
  if (has_neon()) done = paint_wide(out, in, count, look);
#endif
  cover_row_paint_plainly(out + done, in + done, count - done, look);
}

void cover_row_paint_plainly(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look) {
  const uint32_t opacity = (uint32_t)look->opacity;
  const uint32_t tint_share = (uint32_t)look->tint_share;
  for (int x = 0; x < count; x++) {
    const uint32_t alpha = in[x] >> 24;
    if (!alpha) continue;
    const uint32_t colour = tint_share ? cover_mix(in[x], look->tint, tint_share) : in[x];
    const uint32_t share = opacity == COVER_FULL ? alpha : cover_share_of(alpha, opacity);
    out[x] = share == COVER_FULL ? COVER_SOLID | colour : cover_mix(out[x], colour, share);
  }
}

void cover_row_copy(uint32_t *out, const uint32_t *in, int count, uint32_t bits) {
  int x = 0;
#if defined(__arm__) || defined(__ARM_NEON)
  if (has_neon()) x = copy_wide(out, in, count, bits);
#endif
  for (; x < count; x++) out[x] = in[x] | bits;
}

uint32_t cover_mix(uint32_t below, uint32_t above, uint32_t share) {
  return COVER_SOLID | mix_lanes(below & LANES, above & LANES, share) |
    mix_lanes(below >> 8 & 0xffU, above >> 8 & 0xffU, share) << 8;
}

uint32_t cover_share_of(uint32_t share, uint32_t whole) {
  return mix_lanes(0, share, whole);
}

static uint32_t mix_lanes(uint32_t below, uint32_t above, uint32_t share) {
  const uint32_t sum = above * share + below * (255 - share);
  return (sum + (((sum + HALVES) >> 8) & LANES) + HALVES) >> 8 & LANES;
}

#if defined(__arm__)
static int has_neon(void) {
  static int known;
  if (!known) known = getauxval(AT_HWCAP) & HWCAP_WITH_NEON ? 1 : -1;
  return known > 0;
}
#elif defined(__ARM_NEON)
static int has_neon(void) {
  return 1;
}
#endif

#if defined(__arm__) || defined(__ARM_NEON)
static int paint_wide(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look) {
  const uint8x8_t opacity = vdup_n_u8((uint8_t)look->opacity);
  const uint8x8_t tint_share = vdup_n_u8((uint8_t)look->tint_share);
  const int plain = look->opacity == COVER_FULL && !look->tint_share;
  int x = 0;
  for (; x + WIDE <= count; x += WIDE) {
    __builtin_prefetch(in + x + PREFETCH_PIXELS);
    uint8x8x4_t above = vld4_u8((const uint8_t *)(in + x));
    const uint64_t alphas = vget_lane_u64(vreinterpret_u64_u8(above.val[3]), 0);
    if (!alphas) continue;
    if (plain && alphas == UINT64_MAX) {
      vst4_u8((uint8_t *)(out + x), above);
      continue;
    }
    const uint8x8_t share = part_wide(above.val[3], opacity);
    uint8x8x4_t below = vld4_u8((const uint8_t *)(out + x));
    for (int channel = 0; channel < 3; channel++) {
      const uint8x8_t tint = vdup_n_u8((uint8_t)(look->tint >> (8 * channel)));
      const uint8x8_t colour = mix_wide(above.val[channel], tint, tint_share);
      below.val[channel] = mix_wide(below.val[channel], colour, share);
    }
    below.val[3] = vdup_n_u8(255);
    vst4_u8((uint8_t *)(out + x), below);
  }
  return x;
}

static int copy_wide(uint32_t *out, const uint32_t *in, int count, uint32_t bits) {
  const uint32x4_t all = vdupq_n_u32(bits);
  int x = 0;
  for (; x + 2 * WIDE <= count; x += 2 * WIDE) {
    __builtin_prefetch(in + x + PREFETCH_PIXELS);
    vst1q_u32(out + x, vorrq_u32(vld1q_u32(in + x), all));
    vst1q_u32(out + x + 4, vorrq_u32(vld1q_u32(in + x + 4), all));
    vst1q_u32(out + x + 8, vorrq_u32(vld1q_u32(in + x + 8), all));
    vst1q_u32(out + x + 12, vorrq_u32(vld1q_u32(in + x + 12), all));
  }
  return x;
}

static uint8x8_t mix_wide(uint8x8_t below, uint8x8_t above, uint8x8_t share) {
  const uint16x8_t sum = vmlal_u8(vmull_u8(above, share), below, vmvn_u8(share));
  return vrshrn_n_u16(vrsraq_n_u16(sum, sum, 8), 8);
}

static uint8x8_t part_wide(uint8x8_t share, uint8x8_t whole) {
  const uint16x8_t product = vmull_u8(share, whole);
  return vrshrn_n_u16(vrsraq_n_u16(product, product, 8), 8);
}
#endif
