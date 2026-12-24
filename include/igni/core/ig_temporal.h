#ifndef IGNI_TEMPORAL_H
#define IGNI_TEMPORAL_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure ISO C11 Temporal Calendar & Time Engine ====================
 * 100% pure ISO C11 (zero <time.h>, zero POSIX, zero tzdata).
 * Self-contained dead-code-stripped subsystem: apps that never call `ig_temporal_*` /
 * `ig_date_*` / `IG_DATE_PICKER` pay 0 bytes in freestanding WASM.
 *
 * Proleptic Gregorian O(1) civil <-> serial day math (Howard Hinnant algorithm),
 * exact ISO 8601 week numbering, end-of-month clamped duration arithmetic,
 * ISO 8601 parsing/formatting, and optional backend wall-clock queries.
 */

typedef struct {
    int32_t year;   /* proleptic Gregorian year (e.g. 2026) */
    uint8_t month;  /* 1..12 */
    uint8_t day;    /* 1..31 */
} ig_plain_date_t;

typedef struct {
    uint8_t  hour;        /* 0..23 */
    uint8_t  minute;      /* 0..59 */
    uint8_t  second;      /* 0..59 */
    uint16_t millisecond; /* 0..999 */
} ig_plain_time_t;

typedef struct {
    ig_plain_date_t date;
    ig_plain_time_t time;
} ig_plain_datetime_t;

typedef struct {
    int64_t epoch_ms; /* milliseconds since 1970-01-01T00:00:00.000Z */
} ig_instant_t;

typedef struct {
    int32_t years;
    int32_t months;
    int32_t days;
    int32_t hours;
    int32_t minutes;
    int32_t seconds;
    int32_t milliseconds;
} ig_duration_t;

typedef struct {
    ig_plain_date_t start;
    ig_plain_date_t end;
} ig_date_range_t;

/* Convenience constructors */
static inline ig_plain_date_t ig_plain_date(int32_t y, uint8_t m, uint8_t d) {
    ig_plain_date_t out = { y, m, d };
    return out;
}

static inline ig_plain_time_t ig_plain_time(uint8_t h, uint8_t m, uint8_t s, uint16_t ms) {
    ig_plain_time_t out = { h, m, s, ms };
    return out;
}

static inline ig_plain_datetime_t ig_plain_datetime(ig_plain_date_t d, ig_plain_time_t t) {
    ig_plain_datetime_t out = { d, t };
    return out;
}

static inline ig_instant_t ig_instant(int64_t epoch_ms) {
    ig_instant_t out = { epoch_ms };
    return out;
}

/* Calendar predicates & O(1) civil <-> epoch-day conversions */
bool            ig_date_is_leap_year(int32_t year);
uint8_t         ig_date_days_in_month(int32_t year, uint8_t month);
bool            ig_date_is_valid(ig_plain_date_t d);
bool            ig_time_is_valid(ig_plain_time_t t);
bool            ig_datetime_is_valid(ig_plain_datetime_t dt);

int64_t         ig_date_to_epoch_days(ig_plain_date_t d);
ig_plain_date_t ig_date_from_epoch_days(int64_t z);

/* Weekday (0 = Sunday .. 6 = Saturday), Day of Year (1..366), ISO 8601 Week (1..53) */
uint8_t         ig_date_day_of_week(ig_plain_date_t d);
uint16_t        ig_date_day_of_year(ig_plain_date_t d);
uint8_t         ig_date_iso_week(ig_plain_date_t d, int32_t *out_iso_year);

/* Comparison, clamping, difference & packing */
int32_t         ig_date_compare(ig_plain_date_t a, ig_plain_date_t b);
ig_plain_date_t ig_date_clamp(ig_plain_date_t d, ig_plain_date_t lo, ig_plain_date_t hi);
int64_t         ig_date_days_between(ig_plain_date_t a, ig_plain_date_t b);
int32_t         ig_date_pack(ig_plain_date_t d);      /* YYYYMMDD (e.g. 20260315) for ig_sig_i32 */
ig_plain_date_t ig_date_unpack(int32_t yyyymmdd);
int32_t         ig_time_compare(ig_plain_time_t a, ig_plain_time_t b);

/* Exact duration arithmetic (end-of-month clamping: e.g. Jan 31 + 1 month -> Feb 28/29) */
ig_plain_date_t     ig_date_add_days(ig_plain_date_t d, int64_t delta_days);
ig_plain_date_t     ig_date_add_months(ig_plain_date_t d, int32_t delta_months);
ig_plain_date_t     ig_date_add_years(ig_plain_date_t d, int32_t delta_years);
ig_plain_date_t     ig_date_add_duration(ig_plain_date_t d, ig_duration_t dur);
ig_plain_datetime_t ig_datetime_add_duration(ig_plain_datetime_t dt, ig_duration_t dur);

/* Instant <-> Local PlainDateTime given UTC offset in minutes (e.g. -300 for UTC-5, +120 for UTC+2) */
ig_plain_datetime_t ig_instant_to_datetime(ig_instant_t inst, int32_t utc_offset_min);
ig_instant_t        ig_datetime_to_instant(ig_plain_datetime_t dt, int32_t utc_offset_min);

/* ISO 8601 formatting & parsing */
bool ig_date_format_iso(ig_plain_date_t d, char *out, size_t cap);
bool ig_date_parse_iso(const char *s, ig_plain_date_t *out);
bool ig_time_format_iso(ig_plain_time_t t, bool include_ms, char *out, size_t cap);
bool ig_time_parse_iso(const char *s, ig_plain_time_t *out);
bool ig_datetime_format_iso(ig_plain_datetime_t dt, bool include_ms, char *out, size_t cap);
bool ig_datetime_parse_iso(const char *s, ig_plain_datetime_t *out);
bool ig_instant_format_iso(ig_instant_t inst, bool include_ms, char *out, size_t cap);
bool ig_instant_parse_iso(const char *s, ig_instant_t *out);

/* Wall-clock queries powered by optional ig_backend_vtable_t.now_wall_clock hook
 * (falls back deterministically to 2026-01-01T00:00:00Z when no backend wall clock is installed). */
bool                ig_temporal_now_instant(const ig_ctx_t *ctx, ig_instant_t *out_inst,
                                            int32_t *out_utc_offset_min);
ig_plain_datetime_t ig_temporal_now(const ig_ctx_t *ctx);
ig_plain_date_t     ig_temporal_today(const ig_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_TEMPORAL_H */
