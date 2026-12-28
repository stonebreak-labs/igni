#include "ig_internal.h"

#include <math.h>

#ifndef IG_VEC_PI
#define IG_VEC_PI  3.14159265358979323846f
#endif
#ifndef IG_VEC_TAU
#define IG_VEC_TAU 6.28318530717958647692f
#endif

/* ==================== Compact 24x24 Optical Vector Icon Bytecode ====================
 * Coordinates are quantized to 0.1 viewBox units (0.0..24.0 -> 0..240) so every icon
 * fits in ~12-30 bytes of read-only data instead of hundreds of bytes of float code.
 */
enum {
    IC_OP_END    = 0u,
    IC_OP_STROKE = 1u,
    IC_OP_FILL   = 2u,
    IC_OP_SW     = 3u,
    IC_OP_M      = 4u,
    IC_OP_L      = 5u,
    IC_OP_Q      = 6u,
    IC_OP_C      = 7u,
    IC_OP_Z      = 8u,
    IC_OP_CIRC   = 9u,
    IC_OP_RR     = 10u,
    IC_OP_ARC    = 11u,
    IC_OP_RAYS   = 12u
};

#define IQ_(v)        ((uint8_t)((int)((v) * 10.0f + 0.5f)))
#define IA_HI_(deg)   ((uint8_t)(((uint32_t)((deg) + 360)) >> 8))
#define IA_LO_(deg)   ((uint8_t)(((uint32_t)((deg) + 360)) & 0xFFu))

#define IC_STROKE                      IC_OP_STROKE
#define IC_FILL                        IC_OP_FILL
#define IC_SW(w)                       IC_OP_SW, IQ_(w)
#define IC_M(x, y)                     IC_OP_M, IQ_(x), IQ_(y)
#define IC_L(x, y)                     IC_OP_L, IQ_(x), IQ_(y)
#define IC_Q(cx, cy, x, y)             IC_OP_Q, IQ_(cx), IQ_(cy), IQ_(x), IQ_(y)
#define IC_C(x1, y1, x2, y2, x, y)     IC_OP_C, IQ_(x1), IQ_(y1), IQ_(x2), IQ_(y2), IQ_(x), IQ_(y)
#define IC_Z                           IC_OP_Z
#define IC_CIRC(cx, cy, r)             IC_OP_CIRC, IQ_(cx), IQ_(cy), IQ_(r)
#define IC_RR(x, y, w, h, r)           IC_OP_RR, IQ_(x), IQ_(y), IQ_(w), IQ_(h), IQ_(r)
#define IC_ARC(cx, cy, r, a0, a1, mv)  IC_OP_ARC, IQ_(cx), IQ_(cy), IQ_(r), \
                                       IA_HI_(a0), IA_LO_(a0), IA_HI_(a1), IA_LO_(a1), (uint8_t)(mv)
#define IC_RAYS(cx, cy, r0, r1, n)     IC_OP_RAYS, IQ_(cx), IQ_(cy), IQ_(r0), IQ_(r1), (uint8_t)(n)
#define IC_SEG(x0, y0, x1, y1)         IC_M(x0, y0), IC_L(x1, y1)

/* ── Core Icons (1..33: ABI-locked enum positions preserved 100% intact) ── */

static const uint8_t k_ic_plus[] = {
    IC_SEG(12.0f, 5.0f, 12.0f, 19.0f), IC_SEG(5.0f, 12.0f, 19.0f, 12.0f), IC_OP_END
};
static const uint8_t k_ic_minus[] = {
    IC_SEG(5.0f, 12.0f, 19.0f, 12.0f), IC_OP_END
};
static const uint8_t k_ic_close[] = {
    IC_SEG(6.0f, 6.0f, 18.0f, 18.0f), IC_SEG(18.0f, 6.0f, 6.0f, 18.0f), IC_OP_END
};
static const uint8_t k_ic_check[] = {
    IC_M(4.5f, 12.5f), IC_L(9.5f, 17.5f), IC_L(19.5f, 6.5f), IC_OP_END
};
static const uint8_t k_ic_chev_r[] = {
    IC_M(9.0f, 6.0f), IC_L(15.0f, 12.0f), IC_L(9.0f, 18.0f), IC_OP_END
};
static const uint8_t k_ic_chev_d[] = {
    IC_M(6.0f, 9.0f), IC_L(12.0f, 15.0f), IC_L(18.0f, 9.0f), IC_OP_END
};
static const uint8_t k_ic_chev_u[] = {
    IC_M(6.0f, 15.0f), IC_L(12.0f, 9.0f), IC_L(18.0f, 15.0f), IC_OP_END
};
static const uint8_t k_ic_chev_l[] = {
    IC_M(15.0f, 6.0f), IC_L(9.0f, 12.0f), IC_L(15.0f, 18.0f), IC_OP_END
};
static const uint8_t k_ic_arrow_r[] = {
    IC_SEG(5.0f, 12.0f, 19.0f, 12.0f),
    IC_M(13.0f, 6.0f), IC_L(19.0f, 12.0f), IC_L(13.0f, 18.0f), IC_OP_END
};
static const uint8_t k_ic_search[] = {
    IC_CIRC(10.5f, 10.5f, 6.5f), IC_SEG(15.5f, 15.5f, 20.5f, 20.5f), IC_OP_END
};
static const uint8_t k_ic_sun[] = {
    IC_CIRC(12.0f, 12.0f, 4.2f), IC_RAYS(12.0f, 12.0f, 7.2f, 9.8f, 8u), IC_OP_END
};
static const uint8_t k_ic_moon[] = {
    IC_ARC(12.5f, 12.0f, 7.5f, 20, 255, 1),
    IC_ARC(16.0f, 9.2f, 5.8f, 221, 77, 0), IC_Z, IC_OP_END
};
static const uint8_t k_ic_sun_moon[] = {
    IC_CIRC(12.0f, 12.0f, 5.2f), IC_RAYS(12.0f, 12.0f, 8.0f, 10.0f, 8u),
    IC_FILL, IC_ARC(12.0f, 12.0f, 5.0f, -90, 90, 1), IC_Z, IC_OP_END
};
static const uint8_t k_ic_settings[] = {
    IC_CIRC(12.0f, 12.0f, 3.2f), IC_CIRC(12.0f, 12.0f, 7.0f),
    IC_RAYS(12.0f, 12.0f, 7.2f, 10.2f, 6u), IC_OP_END
};
static const uint8_t k_ic_play[] = {
    IC_FILL, IC_M(7.0f, 5.0f), IC_L(19.5f, 12.0f), IC_L(7.0f, 19.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_pause[] = {
    IC_FILL, IC_RR(6.0f, 5.0f, 4.2f, 14.0f, 1.0f),
    IC_RR(13.8f, 5.0f, 4.2f, 14.0f, 1.0f), IC_OP_END
};
static const uint8_t k_ic_folder[] = {
    IC_M(3.5f, 6.5f), IC_L(9.5f, 6.5f), IC_L(11.5f, 9.0f), IC_L(20.5f, 9.0f),
    IC_L(20.5f, 18.5f), IC_L(3.5f, 18.5f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_file[] = {
    IC_M(6.0f, 3.5f), IC_L(14.0f, 3.5f), IC_L(18.5f, 8.0f), IC_L(18.5f, 20.5f),
    IC_L(6.0f, 20.5f), IC_Z,
    IC_M(13.5f, 3.5f), IC_L(13.5f, 8.5f), IC_L(18.5f, 8.5f), IC_OP_END
};
static const uint8_t k_ic_code[] = {
    IC_M(8.0f, 7.5f), IC_L(3.5f, 12.0f), IC_L(8.0f, 16.5f),
    IC_M(16.0f, 7.5f), IC_L(20.5f, 12.0f), IC_L(16.0f, 16.5f),
    IC_SEG(13.8f, 5.5f, 10.2f, 18.5f), IC_OP_END
};
static const uint8_t k_ic_terminal[] = {
    IC_RR(3.0f, 4.5f, 18.0f, 15.0f, 2.5f),
    IC_M(7.0f, 9.5f), IC_L(10.5f, 12.5f), IC_L(7.0f, 15.5f),
    IC_SEG(12.5f, 15.5f, 17.0f, 15.5f), IC_OP_END
};
static const uint8_t k_ic_sliders[] = {
    IC_SEG(4.0f, 7.0f, 20.0f, 7.0f), IC_SEG(4.0f, 12.0f, 20.0f, 12.0f),
    IC_SEG(4.0f, 17.0f, 20.0f, 17.0f),
    IC_FILL, IC_CIRC(9.0f, 7.0f, 2.2f), IC_CIRC(15.5f, 12.0f, 2.2f),
    IC_CIRC(10.5f, 17.0f, 2.2f), IC_OP_END
};
static const uint8_t k_ic_layers[] = {
    IC_M(12.0f, 4.0f), IC_L(20.5f, 8.5f), IC_L(12.0f, 13.0f), IC_L(3.5f, 8.5f), IC_Z,
    IC_M(3.5f, 12.5f), IC_L(12.0f, 17.0f), IC_L(20.5f, 12.5f),
    IC_M(3.5f, 16.5f), IC_L(12.0f, 21.0f), IC_L(20.5f, 16.5f), IC_OP_END
};
static const uint8_t k_ic_sparkles[] = {
    IC_SW(1.6f),
    IC_SEG(18.5f, 4.0f, 18.5f, 7.5f), IC_SEG(16.8f, 5.8f, 20.3f, 5.8f),
    IC_FILL, IC_M(12.0f, 3.0f),
    IC_Q(12.5f, 11.5f, 21.0f, 12.0f), IC_Q(12.5f, 12.5f, 12.0f, 21.0f),
    IC_Q(11.5f, 12.5f, 3.0f, 12.0f), IC_Q(11.5f, 11.5f, 12.0f, 3.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_copy[] = {
    IC_RR(9.0f, 9.0f, 11.0f, 11.0f, 2.0f),
    IC_M(15.0f, 9.0f), IC_L(15.0f, 5.5f), IC_L(5.0f, 5.5f),
    IC_L(5.0f, 15.5f), IC_L(9.0f, 15.5f), IC_OP_END
};
static const uint8_t k_ic_window[] = {
    IC_RR(3.5f, 4.5f, 17.0f, 15.0f, 2.2f), IC_SEG(3.5f, 9.2f, 20.5f, 9.2f),
    IC_FILL, IC_CIRC(6.8f, 6.9f, 1.0f), IC_CIRC(9.8f, 6.9f, 1.0f), IC_OP_END
};
static const uint8_t k_ic_menu[] = {
    IC_SEG(4.0f, 6.5f, 20.0f, 6.5f), IC_SEG(4.0f, 12.0f, 20.0f, 12.0f),
    IC_SEG(4.0f, 17.5f, 20.0f, 17.5f), IC_OP_END
};
static const uint8_t k_ic_ext_link[] = {
    IC_M(14.0f, 4.5f), IC_L(19.5f, 4.5f), IC_L(19.5f, 10.0f),
    IC_SEG(10.5f, 13.5f, 19.5f, 4.5f),
    IC_M(18.0f, 13.5f), IC_L(18.0f, 19.5f), IC_L(4.5f, 19.5f),
    IC_L(4.5f, 6.0f), IC_L(10.5f, 6.0f), IC_OP_END
};
static const uint8_t k_ic_eye[] = {
    IC_M(2.5f, 12.0f), IC_Q(12.0f, 3.5f, 21.5f, 12.0f),
    IC_Q(12.0f, 20.5f, 2.5f, 12.0f), IC_Z,
    IC_FILL, IC_CIRC(12.0f, 12.0f, 3.0f), IC_OP_END
};
static const uint8_t k_ic_zap[] = {
    IC_FILL, IC_M(13.5f, 2.5f), IC_L(4.5f, 13.5f), IC_L(11.5f, 13.5f),
    IC_L(10.5f, 21.5f), IC_L(19.5f, 10.5f), IC_L(12.5f, 10.5f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_message[] = {
    IC_M(20.5f, 14.5f), IC_Q(20.5f, 16.8f, 18.2f, 16.8f), IC_L(8.2f, 16.8f),
    IC_L(3.8f, 20.5f), IC_L(3.8f, 6.2f), IC_Q(3.8f, 3.8f, 6.2f, 3.8f),
    IC_L(18.2f, 3.8f), IC_Q(20.5f, 3.8f, 20.5f, 6.2f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_info[] = {
    IC_CIRC(12.0f, 12.0f, 8.8f), IC_SEG(12.0f, 11.2f, 12.0f, 16.5f),
    IC_FILL, IC_CIRC(12.0f, 7.8f, 1.2f), IC_OP_END
};
static const uint8_t k_ic_warning[] = {
    IC_M(12.0f, 3.5f), IC_L(21.0f, 19.5f), IC_L(3.0f, 19.5f), IC_Z,
    IC_SEG(12.0f, 9.2f, 12.0f, 14.0f),
    IC_FILL, IC_CIRC(12.0f, 16.9f, 1.1f), IC_OP_END
};
static const uint8_t k_ic_error[] = {
    IC_CIRC(12.0f, 12.0f, 8.8f),
    IC_SEG(8.8f, 8.8f, 15.2f, 15.2f), IC_SEG(15.2f, 8.8f, 8.8f, 15.2f), IC_OP_END
};

/* ── Media & Audio Icons (34..48) ── */

static const uint8_t k_ic_stop[] = {
    IC_FILL, IC_RR(6.0f, 6.0f, 12.0f, 12.0f, 2.0f), IC_OP_END
};
static const uint8_t k_ic_skip_prev[] = {
    IC_FILL, IC_RR(5.0f, 5.5f, 2.5f, 13.0f, 0.8f),
    IC_M(19.0f, 5.5f), IC_L(9.5f, 12.0f), IC_L(19.0f, 18.5f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_skip_next[] = {
    IC_FILL, IC_M(5.0f, 5.5f), IC_L(14.5f, 12.0f), IC_L(5.0f, 18.5f), IC_Z,
    IC_RR(16.5f, 5.5f, 2.5f, 13.0f, 0.8f), IC_OP_END
};
static const uint8_t k_ic_shuffle[] = {
    IC_SW(1.9f),
    IC_M(3.5f, 17.0f), IC_L(8.0f, 17.0f), IC_L(15.5f, 7.0f), IC_L(20.0f, 7.0f),
    IC_M(17.0f, 4.5f), IC_L(20.0f, 7.0f), IC_L(17.0f, 9.5f),
    IC_M(3.5f, 7.0f), IC_L(8.0f, 7.0f), IC_L(10.5f, 10.3f),
    IC_M(13.2f, 13.8f), IC_L(15.5f, 17.0f), IC_L(20.0f, 17.0f),
    IC_M(17.0f, 14.5f), IC_L(20.0f, 17.0f), IC_L(17.0f, 19.5f), IC_OP_END
};
static const uint8_t k_ic_repeat[] = {
    IC_SW(1.9f),
    IC_M(4.0f, 11.5f), IC_L(4.0f, 9.0f), IC_Q(4.0f, 6.5f, 6.5f, 6.5f), IC_L(19.5f, 6.5f),
    IC_M(16.5f, 4.0f), IC_L(19.5f, 6.5f), IC_L(16.5f, 9.0f),
    IC_M(20.0f, 12.5f), IC_L(20.0f, 15.0f), IC_Q(20.0f, 17.5f, 17.5f, 17.5f), IC_L(4.5f, 17.5f),
    IC_M(7.5f, 15.0f), IC_L(4.5f, 17.5f), IC_L(7.5f, 20.0f), IC_OP_END
};
static const uint8_t k_ic_repeat_one[] = {
    IC_SW(1.8f),
    IC_M(4.0f, 11.5f), IC_L(4.0f, 9.0f), IC_Q(4.0f, 6.5f, 6.5f, 6.5f), IC_L(19.5f, 6.5f),
    IC_M(16.5f, 4.0f), IC_L(19.5f, 6.5f), IC_L(16.5f, 9.0f),
    IC_M(20.0f, 12.5f), IC_L(20.0f, 15.0f), IC_Q(20.0f, 17.5f, 17.5f, 17.5f), IC_L(4.5f, 17.5f),
    IC_M(7.5f, 15.0f), IC_L(4.5f, 17.5f), IC_L(7.5f, 20.0f),
    IC_M(11.0f, 10.2f), IC_L(12.4f, 9.2f), IC_L(12.4f, 14.8f), IC_OP_END
};
static const uint8_t k_ic_volume[] = {
    IC_SW(1.9f),
    IC_M(3.5f, 9.5f), IC_L(7.5f, 9.5f), IC_L(12.5f, 5.5f), IC_L(12.5f, 18.5f),
    IC_L(7.5f, 14.5f), IC_L(3.5f, 14.5f), IC_Z,
    IC_ARC(13.0f, 12.0f, 3.6f, -42, 42, 1),
    IC_ARC(13.0f, 12.0f, 6.8f, -46, 46, 1), IC_OP_END
};
static const uint8_t k_ic_volume_low[] = {
    IC_SW(1.9f),
    IC_M(5.0f, 9.5f), IC_L(9.0f, 9.5f), IC_L(14.0f, 5.5f), IC_L(14.0f, 18.5f),
    IC_L(9.0f, 14.5f), IC_L(5.0f, 14.5f), IC_Z,
    IC_ARC(14.5f, 12.0f, 3.8f, -42, 42, 1), IC_OP_END
};
static const uint8_t k_ic_volume_mute[] = {
    IC_SW(1.9f),
    IC_M(3.5f, 9.5f), IC_L(7.5f, 9.5f), IC_L(12.5f, 5.5f), IC_L(12.5f, 18.5f),
    IC_L(7.5f, 14.5f), IC_L(3.5f, 14.5f), IC_Z,
    IC_SEG(16.0f, 9.5f, 20.5f, 14.5f), IC_SEG(20.5f, 9.5f, 16.0f, 14.5f), IC_OP_END
};
static const uint8_t k_ic_radio[] = {
    IC_SW(1.8f),
    IC_ARC(12.0f, 12.0f, 5.0f, 138, 222, 1), IC_ARC(12.0f, 12.0f, 5.0f, -42, 42, 1),
    IC_ARC(12.0f, 12.0f, 8.5f, 135, 225, 1), IC_ARC(12.0f, 12.0f, 8.5f, -45, 45, 1),
    IC_FILL, IC_CIRC(12.0f, 12.0f, 1.8f), IC_OP_END
};
static const uint8_t k_ic_queue[] = {
    IC_SW(1.9f),
    IC_SEG(3.5f, 6.5f, 20.5f, 6.5f),
    IC_SEG(3.5f, 12.0f, 14.5f, 12.0f),
    IC_SEG(3.5f, 17.5f, 12.5f, 17.5f),
    IC_FILL, IC_M(16.0f, 12.5f), IC_L(21.0f, 15.5f), IC_L(16.0f, 18.5f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_lyrics[] = {
    IC_SW(1.8f),
    IC_SEG(3.5f, 6.5f, 12.5f, 6.5f),
    IC_SEG(3.5f, 11.5f, 10.5f, 11.5f),
    IC_SEG(3.5f, 16.5f, 9.5f, 16.5f),
    IC_M(15.5f, 17.0f), IC_L(15.5f, 7.5f), IC_L(20.5f, 6.0f), IC_L(20.5f, 15.0f),
    IC_FILL, IC_CIRC(13.8f, 17.3f, 1.8f), IC_CIRC(18.8f, 15.3f, 1.8f), IC_OP_END
};
static const uint8_t k_ic_equalizer[] = {
    IC_SW(2.2f),
    IC_SEG(5.0f, 10.0f, 5.0f, 19.0f),
    IC_SEG(9.7f, 5.0f, 9.7f, 19.0f),
    IC_SEG(14.3f, 12.5f, 14.3f, 19.0f),
    IC_SEG(19.0f, 7.5f, 19.0f, 19.0f), IC_OP_END
};
static const uint8_t k_ic_mic[] = {
    IC_SW(1.9f),
    IC_RR(9.0f, 3.5f, 6.0f, 10.5f, 3.0f),
    IC_ARC(12.0f, 11.0f, 6.0f, 0, 180, 1),
    IC_SEG(12.0f, 17.0f, 12.0f, 20.5f),
    IC_SEG(8.5f, 20.5f, 15.5f, 20.5f), IC_OP_END
};
static const uint8_t k_ic_mic_off[] = {
    IC_SW(1.8f),
    IC_RR(9.0f, 3.5f, 6.0f, 10.5f, 3.0f),
    IC_ARC(12.0f, 11.0f, 6.0f, 0, 180, 1),
    IC_SEG(12.0f, 17.0f, 12.0f, 20.5f),
    IC_SEG(8.5f, 20.5f, 15.5f, 20.5f),
    IC_SEG(4.0f, 4.0f, 20.0f, 20.0f), IC_OP_END
};

/* ── Actions & Feedback Icons (49..57) ── */

static const uint8_t k_ic_heart[] = {
    IC_SW(1.9f),
    IC_M(12.0f, 20.0f),
    IC_C(5.0f, 15.2f, 3.5f, 11.0f, 3.5f, 8.2f),
    IC_C(3.5f, 5.2f, 5.8f, 3.5f, 8.3f, 3.5f),
    IC_C(10.1f, 3.5f, 11.4f, 4.5f, 12.0f, 5.8f),
    IC_C(12.6f, 4.5f, 13.9f, 3.5f, 15.7f, 3.5f),
    IC_C(18.2f, 3.5f, 20.5f, 5.2f, 20.5f, 8.2f),
    IC_C(20.5f, 11.0f, 19.0f, 15.2f, 12.0f, 20.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_heart_fill[] = {
    IC_FILL,
    IC_M(12.0f, 20.0f),
    IC_C(5.0f, 15.2f, 3.5f, 11.0f, 3.5f, 8.2f),
    IC_C(3.5f, 5.2f, 5.8f, 3.5f, 8.3f, 3.5f),
    IC_C(10.1f, 3.5f, 11.4f, 4.5f, 12.0f, 5.8f),
    IC_C(12.6f, 4.5f, 13.9f, 3.5f, 15.7f, 3.5f),
    IC_C(18.2f, 3.5f, 20.5f, 5.2f, 20.5f, 8.2f),
    IC_C(20.5f, 11.0f, 19.0f, 15.2f, 12.0f, 20.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_thumb_up[] = {
    IC_SW(1.8f),
    IC_RR(3.5f, 10.5f, 4.0f, 9.5f, 1.0f),
    IC_M(7.5f, 11.0f), IC_L(11.0f, 4.5f), IC_Q(12.8f, 4.5f, 12.8f, 6.5f),
    IC_L(12.5f, 10.0f), IC_L(18.5f, 10.0f), IC_Q(20.5f, 10.0f, 20.2f, 12.0f),
    IC_L(19.0f, 18.2f), IC_Q(18.7f, 20.0f, 16.8f, 20.0f), IC_L(7.5f, 20.0f), IC_OP_END
};
static const uint8_t k_ic_star[] = {
    IC_SW(1.8f),
    IC_M(12.0f, 3.5f), IC_L(14.5f, 8.8f), IC_L(20.4f, 9.6f), IC_L(16.1f, 13.6f),
    IC_L(17.2f, 19.5f), IC_L(12.0f, 16.6f), IC_L(6.8f, 19.5f), IC_L(7.9f, 13.6f),
    IC_L(3.6f, 9.6f), IC_L(9.5f, 8.8f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_pin[] = {
    IC_SW(1.8f),
    IC_SEG(14.5f, 4.0f, 20.0f, 9.5f),
    IC_M(15.5f, 5.0f), IC_L(11.5f, 9.5f), IC_L(8.0f, 9.5f),
    IC_L(14.5f, 16.0f), IC_L(14.5f, 12.5f), IC_L(19.0f, 8.5f),
    IC_SEG(11.2f, 12.8f, 4.5f, 19.5f), IC_OP_END
};
static const uint8_t k_ic_more_h[] = {
    IC_FILL, IC_CIRC(5.5f, 12.0f, 1.8f), IC_CIRC(12.0f, 12.0f, 1.8f),
    IC_CIRC(18.5f, 12.0f, 1.8f), IC_OP_END
};
static const uint8_t k_ic_more_v[] = {
    IC_FILL, IC_CIRC(12.0f, 5.5f, 1.8f), IC_CIRC(12.0f, 12.0f, 1.8f),
    IC_CIRC(12.0f, 18.5f, 1.8f), IC_OP_END
};
static const uint8_t k_ic_maximize[] = {
    IC_SW(1.9f),
    IC_M(14.5f, 4.5f), IC_L(19.5f, 4.5f), IC_L(19.5f, 9.5f),
    IC_SEG(19.5f, 4.5f, 14.0f, 10.0f),
    IC_M(9.5f, 19.5f), IC_L(4.5f, 19.5f), IC_L(4.5f, 14.5f),
    IC_SEG(4.5f, 19.5f, 10.0f, 14.0f), IC_OP_END
};
static const uint8_t k_ic_minimize[] = {
    IC_SW(1.9f),
    IC_M(14.0f, 5.0f), IC_L(14.0f, 10.0f), IC_L(19.0f, 10.0f),
    IC_SEG(19.5f, 4.5f, 14.0f, 10.0f),
    IC_M(10.0f, 19.0f), IC_L(10.0f, 14.0f), IC_L(5.0f, 14.0f),
    IC_SEG(4.5f, 19.5f, 10.0f, 14.0f), IC_OP_END
};

/* ── Desktop, Time & System Icons (58..65) ── */

static const uint8_t k_ic_globe[] = {
    IC_SW(1.8f),
    IC_CIRC(12.0f, 12.0f, 8.8f),
    IC_SEG(3.2f, 12.0f, 20.8f, 12.0f),
    IC_M(12.0f, 3.2f), IC_Q(16.8f, 12.0f, 12.0f, 20.8f),
    IC_M(12.0f, 3.2f), IC_Q(7.2f, 12.0f, 12.0f, 20.8f), IC_OP_END
};
static const uint8_t k_ic_calendar[] = {
    IC_SW(1.8f),
    IC_RR(3.5f, 5.5f, 17.0f, 15.0f, 2.2f),
    IC_SEG(3.5f, 10.2f, 20.5f, 10.2f),
    IC_SEG(8.0f, 3.5f, 8.0f, 7.0f),
    IC_SEG(16.0f, 3.5f, 16.0f, 7.0f), IC_OP_END
};
static const uint8_t k_ic_clock[] = {
    IC_SW(1.9f),
    IC_CIRC(12.0f, 12.0f, 8.8f),
    IC_M(12.0f, 7.0f), IC_L(12.0f, 12.0f), IC_L(15.8f, 14.2f), IC_OP_END
};
static const uint8_t k_ic_cloud[] = {
    IC_SW(1.9f),
    IC_M(7.0f, 18.0f), IC_L(17.5f, 18.0f),
    IC_C(20.0f, 18.0f, 21.2f, 16.2f, 21.2f, 14.2f),
    IC_C(21.2f, 12.2f, 19.6f, 10.6f, 17.6f, 10.5f),
    IC_C(17.0f, 7.4f, 14.4f, 5.5f, 11.4f, 5.5f),
    IC_C(8.2f, 5.5f, 5.8f, 7.9f, 5.6f, 10.9f),
    IC_C(3.8f, 11.4f, 2.8f, 12.9f, 2.8f, 14.6f),
    IC_C(2.8f, 16.6f, 4.6f, 18.0f, 7.0f, 18.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_wifi[] = {
    IC_SW(1.9f),
    IC_ARC(12.0f, 18.5f, 12.0f, 228, 312, 1),
    IC_ARC(12.0f, 18.5f, 8.2f, 228, 312, 1),
    IC_ARC(12.0f, 18.5f, 4.5f, 228, 312, 1),
    IC_FILL, IC_CIRC(12.0f, 18.5f, 1.4f), IC_OP_END
};
static const uint8_t k_ic_bluetooth[] = {
    IC_SW(1.9f),
    IC_M(6.8f, 7.5f), IC_L(17.2f, 16.5f), IC_L(12.0f, 20.5f),
    IC_L(12.0f, 3.5f), IC_L(17.2f, 7.5f), IC_L(6.8f, 16.5f), IC_OP_END
};
static const uint8_t k_ic_battery[] = {
    IC_SW(1.8f),
    IC_RR(2.8f, 7.0f, 16.2f, 10.0f, 2.0f),
    IC_SEG(21.2f, 10.0f, 21.2f, 14.0f),
    IC_FILL, IC_RR(5.4f, 9.6f, 8.8f, 4.8f, 0.8f), IC_OP_END
};
static const uint8_t k_ic_cpu[] = {
    IC_SW(1.8f),
    IC_RR(6.5f, 6.5f, 11.0f, 11.0f, 1.8f),
    IC_RR(9.8f, 9.8f, 4.4f, 4.4f, 0.6f),
    IC_SEG(9.5f, 3.5f, 9.5f, 6.5f),   IC_SEG(14.5f, 3.5f, 14.5f, 6.5f),
    IC_SEG(9.5f, 17.5f, 9.5f, 20.5f), IC_SEG(14.5f, 17.5f, 14.5f, 20.5f),
    IC_SEG(3.5f, 9.5f, 6.5f, 9.5f),   IC_SEG(3.5f, 14.5f, 6.5f, 14.5f),
    IC_SEG(17.5f, 9.5f, 20.5f, 9.5f), IC_SEG(17.5f, 14.5f, 20.5f, 14.5f), IC_OP_END
};

/* ── Paired Filled Feedback Icons (66..70) ── */

static const uint8_t k_ic_thumb_up_fill[] = {
    IC_FILL,
    IC_RR(3.5f, 10.5f, 3.6f, 9.5f, 1.0f),
    IC_M(8.2f, 11.0f), IC_L(11.4f, 4.5f), IC_Q(13.2f, 4.5f, 13.2f, 6.5f),
    IC_L(12.9f, 10.0f), IC_L(18.5f, 10.0f), IC_Q(20.5f, 10.0f, 20.2f, 12.0f),
    IC_L(19.0f, 18.2f), IC_Q(18.7f, 20.0f, 16.8f, 20.0f), IC_L(8.2f, 20.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_thumb_down[] = {
    IC_SW(1.8f),
    IC_RR(16.5f, 4.0f, 4.0f, 9.5f, 1.0f),
    IC_M(16.5f, 13.0f), IC_L(13.0f, 19.5f), IC_Q(11.2f, 19.5f, 11.2f, 17.5f),
    IC_L(11.5f, 14.0f), IC_L(5.5f, 14.0f), IC_Q(3.5f, 14.0f, 3.8f, 12.0f),
    IC_L(5.0f, 5.8f), IC_Q(5.3f, 4.0f, 7.2f, 4.0f), IC_L(16.5f, 4.0f), IC_OP_END
};
static const uint8_t k_ic_thumb_down_fill[] = {
    IC_FILL,
    IC_RR(16.9f, 4.0f, 3.6f, 9.5f, 1.0f),
    IC_M(15.8f, 13.0f), IC_L(12.6f, 19.5f), IC_Q(10.8f, 19.5f, 10.8f, 17.5f),
    IC_L(11.1f, 14.0f), IC_L(5.5f, 14.0f), IC_Q(3.5f, 14.0f, 3.8f, 12.0f),
    IC_L(5.0f, 5.8f), IC_Q(5.3f, 4.0f, 7.2f, 4.0f), IC_L(15.8f, 4.0f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_star_fill[] = {
    IC_FILL,
    IC_M(12.0f, 3.5f), IC_L(14.5f, 8.8f), IC_L(20.4f, 9.6f), IC_L(16.1f, 13.6f),
    IC_L(17.2f, 19.5f), IC_L(12.0f, 16.6f), IC_L(6.8f, 19.5f), IC_L(7.9f, 13.6f),
    IC_L(3.6f, 9.6f), IC_L(9.5f, 8.8f), IC_Z, IC_OP_END
};
static const uint8_t k_ic_pin_fill[] = {
    IC_SW(1.8f),
    IC_SEG(11.2f, 12.8f, 4.5f, 19.5f),
    IC_FILL,
    IC_M(14.5f, 4.0f), IC_L(20.0f, 9.5f), IC_L(18.8f, 10.7f), IC_L(14.5f, 12.5f),
    IC_L(14.5f, 16.0f), IC_L(8.0f, 9.5f), IC_L(11.5f, 9.5f), IC_L(13.3f, 5.2f), IC_Z, IC_OP_END
};

static const uint8_t *const k_icon_table[IG_ICON_COUNT] = {
    [IG_ICON_PLUS]          = k_ic_plus,
    [IG_ICON_MINUS]         = k_ic_minus,
    [IG_ICON_CLOSE]         = k_ic_close,
    [IG_ICON_CHECK]         = k_ic_check,
    [IG_ICON_CHEVRON_RIGHT] = k_ic_chev_r,
    [IG_ICON_CHEVRON_DOWN]  = k_ic_chev_d,
    [IG_ICON_SEARCH]        = k_ic_search,
    [IG_ICON_SETTINGS]      = k_ic_settings,
    [IG_ICON_SUN_MOON]      = k_ic_sun_moon,
    [IG_ICON_PLAY]          = k_ic_play,
    [IG_ICON_PAUSE]         = k_ic_pause,
    [IG_ICON_FOLDER]        = k_ic_folder,
    [IG_ICON_FILE]          = k_ic_file,
    [IG_ICON_CODE]          = k_ic_code,
    [IG_ICON_INFO]          = k_ic_info,
    [IG_ICON_WARNING]       = k_ic_warning,
    [IG_ICON_ERROR]         = k_ic_error,
    [IG_ICON_SUN]           = k_ic_sun,
    [IG_ICON_MOON]          = k_ic_moon,
    [IG_ICON_TERMINAL]      = k_ic_terminal,
    [IG_ICON_SLIDERS]       = k_ic_sliders,
    [IG_ICON_LAYERS]        = k_ic_layers,
    [IG_ICON_SPARKLES]      = k_ic_sparkles,
    [IG_ICON_COPY]          = k_ic_copy,
    [IG_ICON_WINDOW]        = k_ic_window,
    [IG_ICON_MENU]          = k_ic_menu,
    [IG_ICON_CHEVRON_UP]    = k_ic_chev_u,
    [IG_ICON_CHEVRON_LEFT]  = k_ic_chev_l,
    [IG_ICON_ARROW_RIGHT]   = k_ic_arrow_r,
    [IG_ICON_EXTERNAL_LINK] = k_ic_ext_link,
    [IG_ICON_EYE]           = k_ic_eye,
    [IG_ICON_ZAP]           = k_ic_zap,
    [IG_ICON_MESSAGE]       = k_ic_message,
    [IG_ICON_STOP]          = k_ic_stop,
    [IG_ICON_SKIP_PREV]     = k_ic_skip_prev,
    [IG_ICON_SKIP_NEXT]     = k_ic_skip_next,
    [IG_ICON_SHUFFLE]       = k_ic_shuffle,
    [IG_ICON_REPEAT]        = k_ic_repeat,
    [IG_ICON_REPEAT_ONE]    = k_ic_repeat_one,
    [IG_ICON_VOLUME]        = k_ic_volume,
    [IG_ICON_VOLUME_LOW]    = k_ic_volume_low,
    [IG_ICON_VOLUME_MUTE]   = k_ic_volume_mute,
    [IG_ICON_RADIO]         = k_ic_radio,
    [IG_ICON_QUEUE]         = k_ic_queue,
    [IG_ICON_LYRICS]        = k_ic_lyrics,
    [IG_ICON_EQUALIZER]     = k_ic_equalizer,
    [IG_ICON_MIC]           = k_ic_mic,
    [IG_ICON_MIC_OFF]       = k_ic_mic_off,
    [IG_ICON_HEART]         = k_ic_heart,
    [IG_ICON_HEART_FILL]    = k_ic_heart_fill,
    [IG_ICON_THUMB_UP]      = k_ic_thumb_up,
    [IG_ICON_STAR]          = k_ic_star,
    [IG_ICON_PIN]           = k_ic_pin,
    [IG_ICON_MORE_HORIZ]    = k_ic_more_h,
    [IG_ICON_MORE_VERT]     = k_ic_more_v,
    [IG_ICON_MAXIMIZE]      = k_ic_maximize,
    [IG_ICON_MINIMIZE]      = k_ic_minimize,
    [IG_ICON_GLOBE]         = k_ic_globe,
    [IG_ICON_CALENDAR]      = k_ic_calendar,
    [IG_ICON_CLOCK]         = k_ic_clock,
    [IG_ICON_CLOUD]         = k_ic_cloud,
    [IG_ICON_WIFI]          = k_ic_wifi,
    [IG_ICON_BLUETOOTH]     = k_ic_bluetooth,
    [IG_ICON_BATTERY]       = k_ic_battery,
    [IG_ICON_CPU]           = k_ic_cpu,
    [IG_ICON_THUMB_UP_FILL] = k_ic_thumb_up_fill,
    [IG_ICON_THUMB_DOWN]    = k_ic_thumb_down,
    [IG_ICON_THUMB_DOWN_FILL] = k_ic_thumb_down_fill,
    [IG_ICON_STAR_FILL]     = k_ic_star_fill,
    [IG_ICON_PIN_FILL]      = k_ic_pin_fill
};

static float ig_ic_deg_rad(const uint8_t *p) {
    int deg = (int)(((uint32_t)p[0] << 8) | (uint32_t)p[1]) - 360;
    return (float)deg * (IG_VEC_PI / 180.0f);
}

bool ig_icon_build_path(ig_icon_t icon, ig_path_t *f, ig_path_t *s, float *out_stroke_w) {
    if (f) ig_path_clear(f);
    if (s) ig_path_clear(s);
    if (out_stroke_w) *out_stroke_w = 2.0f;

    uint32_t id = (uint32_t)icon;
    if (id == 0u || id >= (uint32_t)IG_ICON_COUNT) return false;
    const uint8_t *pc = k_icon_table[id];
    if (!pc) return false;

    ig_path_t *dst = s;
    for (;;) {
        uint8_t op = *pc++;
        if (op == IC_OP_END) break;
        switch (op) {
            case IC_OP_STROKE: dst = s; break;
            case IC_OP_FILL:   dst = f; break;
            case IC_OP_SW:
                if (out_stroke_w) *out_stroke_w = (float)pc[0] * 0.1f;
                pc += 1;
                break;
            case IC_OP_M:
                if (dst) (void)ig_path_move_to(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f);
                pc += 2;
                break;
            case IC_OP_L:
                if (dst) (void)ig_path_line_to(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f);
                pc += 2;
                break;
            case IC_OP_Q:
                if (dst) {
                    (void)ig_path_quad_to(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f,
                                          (float)pc[2] * 0.1f, (float)pc[3] * 0.1f);
                }
                pc += 4;
                break;
            case IC_OP_C:
                if (dst) {
                    (void)ig_path_cubic_to(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f,
                                           (float)pc[2] * 0.1f, (float)pc[3] * 0.1f,
                                           (float)pc[4] * 0.1f, (float)pc[5] * 0.1f);
                }
                pc += 6;
                break;
            case IC_OP_Z:
                if (dst) (void)ig_path_close(dst);
                break;
            case IC_OP_CIRC:
                if (dst) {
                    (void)ig_path_circle(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f,
                                         (float)pc[2] * 0.1f);
                }
                pc += 3;
                break;
            case IC_OP_RR:
                if (dst) {
                    (void)ig_path_rounded_rect(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f,
                                               (float)pc[2] * 0.1f, (float)pc[3] * 0.1f,
                                               (float)pc[4] * 0.1f);
                }
                pc += 5;
                break;
            case IC_OP_ARC:
                if (dst) {
                    (void)ig_path_arc(dst, (float)pc[0] * 0.1f, (float)pc[1] * 0.1f,
                                      (float)pc[2] * 0.1f,
                                      ig_ic_deg_rad(pc + 3), ig_ic_deg_rad(pc + 5),
                                      pc[7] != 0u);
                }
                pc += 8;
                break;
            case IC_OP_RAYS: {
                float cx = (float)pc[0] * 0.1f;
                float cy = (float)pc[1] * 0.1f;
                float r0 = (float)pc[2] * 0.1f;
                float r1 = (float)pc[3] * 0.1f;
                uint8_t n = pc[4];
                if (dst && n > 0u) {
                    for (uint8_t i = 0u; i < n; i++) {
                        float a  = (float)i * (IG_VEC_TAU / (float)n);
                        float ca = cosf(a), sa = sinf(a);
                        (void)ig_path_move_to(dst, cx + ca * r0, cy + sa * r0);
                        (void)ig_path_line_to(dst, cx + ca * r1, cy + sa * r1);
                    }
                }
                pc += 5;
                break;
            }
            default:
                return false;
        }
    }
    return true;
}

bool ig_icon_tessellate(ig_icon_t icon, ig_rect_t rect, ig_rgba_t color,
                         float aa_px, ig_vec_mesh_t *mesh) {
    if (!mesh || icon == IG_ICON_NONE || rect.w <= 0.0f || rect.h <= 0.0f || color.a <= 1e-4f) {
        return false;
    }
    ig_path_t fill_p, stroke_p;
    ig_path_init(&fill_p, mesh->alloc);
    ig_path_init(&stroke_p, mesh->alloc);
    float sw = 2.0f;

    bool ok = ig_icon_build_path(icon, &fill_p, &stroke_p, &sw);
    if (ok) {
        float sz = rect.w < rect.h ? rect.w : rect.h;
        float ox = rect.x + 0.5f * (rect.w - sz);
        float oy = rect.y + 0.5f * (rect.h - sz);
        float sc = sz / 24.0f;
        if (fill_p.count > 0u) {
            ok = ig_vec_tessellate_fill(fill_p.cmds, fill_p.count, ox, oy, sc, sc, color, aa_px, mesh);
        }
        if (ok && stroke_p.count > 0u) {
            float scaled_sw = sw * sc;
            if (scaled_sw < 1.15f) scaled_sw = 1.15f;
            ok = ig_vec_tessellate_stroke(stroke_p.cmds, stroke_p.count, ox, oy, sc, sc,
                                           scaled_sw, color, aa_px, mesh);
        }
    }

    ig_path_free(&fill_p);
    ig_path_free(&stroke_p);
    return ok;
}
