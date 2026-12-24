#include "ig_internal.h"

#include <stdio.h>
#include <string.h>

/* ==================== Pure ISO C11 Temporal Engine ====================
 * Exact proleptic Gregorian O(1) civil <-> epoch-day math (Howard Hinnant algorithm).
 * Zero <time.h>, zero POSIX, zero tzdata, 0 B when unused via LTO/gc-sections.
 */

static int64_t ig_tmp_floor_div(int64_t a, int64_t b) {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) q--;
    return q;
}

static int64_t ig_tmp_floor_mod(int64_t a, int64_t b) {
    int64_t r = a % b;
    if (r < 0) r += (b > 0 ? b : -b);
    return r;
}

bool ig_date_is_leap_year(int32_t year) {
    return (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
}

uint8_t ig_date_days_in_month(int32_t year, uint8_t month) {
    static const uint8_t k_dim[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month < 1u || month > 12u) return 0u;
    if (month == 2u && ig_date_is_leap_year(year)) return 29u;
    return k_dim[month - 1u];
}

bool ig_date_is_valid(ig_plain_date_t d) {
    if (d.month < 1u || d.month > 12u) return false;
    uint8_t dim = ig_date_days_in_month(d.year, d.month);
    return d.day >= 1u && d.day <= dim;
}

bool ig_time_is_valid(ig_plain_time_t t) {
    return t.hour < 24u && t.minute < 60u && t.second < 60u && t.millisecond < 1000u;
}

bool ig_datetime_is_valid(ig_plain_datetime_t dt) {
    return ig_date_is_valid(dt.date) && ig_time_is_valid(dt.time);
}

/* Howard Hinnant civil -> days since 1970-01-01 */
int64_t ig_date_to_epoch_days(ig_plain_date_t d) {
    int64_t y = (int64_t)d.year - (d.month <= 2u ? 1 : 0);
    int64_t m = (int64_t)d.month;
    int64_t day = (int64_t)d.day;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    uint64_t yoe = (uint64_t)(y - era * 400);                                         /* [0, 399] */
    uint64_t doy = (uint64_t)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + day - 1);      /* [0, 365] */
    uint64_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;                          /* [0, 146096] */
    return era * 146097 + (int64_t)doe - 719468;
}

/* Howard Hinnant days since 1970-01-01 -> civil */
ig_plain_date_t ig_date_from_epoch_days(int64_t z) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint64_t doe = (uint64_t)(z - era * 146097);                                      /* [0, 146096] */
    uint64_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;         /* [0, 399] */
    int64_t y = (int64_t)yoe + era * 400;
    uint64_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);                        /* [0, 365] */
    uint64_t mp = (5u * doy + 2u) / 153u;                                             /* [0, 11] */
    uint8_t d = (uint8_t)(doy - (153u * mp + 2u) / 5u + 1u);                          /* [1, 31] */
    uint8_t m = (uint8_t)(mp < 10u ? mp + 3u : mp - 9u);                              /* [1, 12] */
    y += (m <= 2u ? 1 : 0);
    ig_plain_date_t out = { (int32_t)y, m, d };
    return out;
}

uint8_t ig_date_day_of_week(ig_plain_date_t d) {
    /* 1970-01-01 was Thursday (4) */
    int64_t z = ig_date_to_epoch_days(d);
    return (uint8_t)ig_tmp_floor_mod(z + 4, 7);
}

uint16_t ig_date_day_of_year(ig_plain_date_t d) {
    if (!ig_date_is_valid(d)) return 0u;
    ig_plain_date_t jan1 = { d.year, 1u, 1u };
    return (uint16_t)(ig_date_to_epoch_days(d) - ig_date_to_epoch_days(jan1) + 1);
}

uint8_t ig_date_iso_week(ig_plain_date_t d, int32_t *out_iso_year) {
    if (!ig_date_is_valid(d)) {
        if (out_iso_year) *out_iso_year = d.year;
        return 0u;
    }
    /* ISO weekday: Monday = 1 .. Sunday = 7 */
    uint8_t dow = ig_date_day_of_week(d);
    int32_t iso_dow = (dow == 0u) ? 7 : (int32_t)dow;
    /* Thursday of the same ISO week always lies in the ISO week-year */
    ig_plain_date_t thu = ig_date_add_days(d, (int64_t)(4 - iso_dow));
    int32_t iso_year = thu.year;
    if (out_iso_year) *out_iso_year = iso_year;
    uint16_t thu_doy = ig_date_day_of_year(thu);
    return (uint8_t)((thu_doy - 1u) / 7u + 1u);
}

int32_t ig_date_compare(ig_plain_date_t a, ig_plain_date_t b) {
    if (a.year != b.year) return a.year < b.year ? -1 : 1;
    if (a.month != b.month) return a.month < b.month ? -1 : 1;
    if (a.day != b.day) return a.day < b.day ? -1 : 1;
    return 0;
}

ig_plain_date_t ig_date_clamp(ig_plain_date_t d, ig_plain_date_t lo, ig_plain_date_t hi) {
    if (ig_date_is_valid(lo) && ig_date_compare(d, lo) < 0) return lo;
    if (ig_date_is_valid(hi) && ig_date_compare(d, hi) > 0) return hi;
    return d;
}

int64_t ig_date_days_between(ig_plain_date_t a, ig_plain_date_t b) {
    return ig_date_to_epoch_days(b) - ig_date_to_epoch_days(a);
}

int32_t ig_date_pack(ig_plain_date_t d) {
    if (!ig_date_is_valid(d) || d.year < 0 || d.year > 99999) return 0;
    return d.year * 10000 + (int32_t)d.month * 100 + (int32_t)d.day;
}

ig_plain_date_t ig_date_unpack(int32_t yyyymmdd) {
    ig_plain_date_t out = { 0, 0u, 0u };
    if (yyyymmdd <= 0) return out;
    int32_t y = yyyymmdd / 10000;
    int32_t rem = yyyymmdd % 10000;
    int32_t m = rem / 100;
    int32_t d = rem % 100;
    if (m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        out.year  = y;
        out.month = (uint8_t)m;
        out.day   = (uint8_t)d;
        if (!ig_date_is_valid(out)) {
            out.year = 0; out.month = 0u; out.day = 0u;
        }
    }
    return out;
}

int32_t ig_time_compare(ig_plain_time_t a, ig_plain_time_t b) {
    if (a.hour != b.hour) return a.hour < b.hour ? -1 : 1;
    if (a.minute != b.minute) return a.minute < b.minute ? -1 : 1;
    if (a.second != b.second) return a.second < b.second ? -1 : 1;
    if (a.millisecond != b.millisecond) return a.millisecond < b.millisecond ? -1 : 1;
    return 0;
}

ig_plain_date_t ig_date_add_days(ig_plain_date_t d, int64_t delta_days) {
    if (!ig_date_is_valid(d)) return d;
    return ig_date_from_epoch_days(ig_date_to_epoch_days(d) + delta_days);
}

static ig_plain_date_t ig_date_add_months_i64(ig_plain_date_t d, int64_t delta_months) {
    if (!ig_date_is_valid(d)) return d;
    int64_t total = (int64_t)d.year * 12 + (int64_t)(d.month - 1u) + delta_months;
    int64_t ny = ig_tmp_floor_div(total, 12);
    uint8_t nm = (uint8_t)(ig_tmp_floor_mod(total, 12) + 1);
    uint8_t max_d = ig_date_days_in_month((int32_t)ny, nm);
    uint8_t nd = d.day > max_d ? max_d : d.day;
    ig_plain_date_t out = { (int32_t)ny, nm, nd };
    return out;
}

ig_plain_date_t ig_date_add_months(ig_plain_date_t d, int32_t delta_months) {
    return ig_date_add_months_i64(d, (int64_t)delta_months);
}

ig_plain_date_t ig_date_add_years(ig_plain_date_t d, int32_t delta_years) {
    return ig_date_add_months_i64(d, (int64_t)delta_years * 12);
}

ig_plain_date_t ig_date_add_duration(ig_plain_date_t d, ig_duration_t dur) {
    if (!ig_date_is_valid(d)) return d;
    ig_plain_date_t r = d;
    int64_t total_m = (int64_t)dur.years * 12 + (int64_t)dur.months;
    if (total_m != 0) r = ig_date_add_months_i64(r, total_m);
    if (dur.days != 0) r = ig_date_add_days(r, (int64_t)dur.days);
    return r;
}

ig_plain_datetime_t ig_datetime_add_duration(ig_plain_datetime_t dt, ig_duration_t dur) {
    if (!ig_datetime_is_valid(dt)) return dt;
    ig_plain_date_t d = ig_date_add_duration(dt.date, dur);
    int64_t tod_ms = ((int64_t)dt.time.hour * 3600 +
                      (int64_t)dt.time.minute * 60 +
                      (int64_t)dt.time.second) * 1000 +
                     (int64_t)dt.time.millisecond;
    int64_t delta_ms = ((int64_t)dur.hours * 3600 +
                        (int64_t)dur.minutes * 60 +
                        (int64_t)dur.seconds) * 1000 +
                       (int64_t)dur.milliseconds;
    int64_t sum_ms = tod_ms + delta_ms;
    const int64_t ms_per_day = 86400000LL;
    int64_t extra_days = ig_tmp_floor_div(sum_ms, ms_per_day);
    int64_t rem_ms = ig_tmp_floor_mod(sum_ms, ms_per_day);
    if (extra_days != 0) d = ig_date_add_days(d, extra_days);

    ig_plain_datetime_t out;
    out.date             = d;
    out.time.millisecond = (uint16_t)(rem_ms % 1000);
    rem_ms /= 1000;
    out.time.second      = (uint8_t)(rem_ms % 60);
    rem_ms /= 60;
    out.time.minute      = (uint8_t)(rem_ms % 60);
    out.time.hour        = (uint8_t)(rem_ms / 60);
    return out;
}

ig_plain_datetime_t ig_instant_to_datetime(ig_instant_t inst, int32_t utc_offset_min) {
    const int64_t ms_per_day = 86400000LL;
    int64_t local_ms = inst.epoch_ms + (int64_t)utc_offset_min * 60000LL;
    int64_t days     = ig_tmp_floor_div(local_ms, ms_per_day);
    int64_t rem_ms   = ig_tmp_floor_mod(local_ms, ms_per_day);

    ig_plain_datetime_t out;
    out.date             = ig_date_from_epoch_days(days);
    out.time.millisecond = (uint16_t)(rem_ms % 1000);
    rem_ms /= 1000;
    out.time.second      = (uint8_t)(rem_ms % 60);
    rem_ms /= 60;
    out.time.minute      = (uint8_t)(rem_ms % 60);
    out.time.hour        = (uint8_t)(rem_ms / 60);
    return out;
}

ig_instant_t ig_datetime_to_instant(ig_plain_datetime_t dt, int32_t utc_offset_min) {
    int64_t days = ig_date_to_epoch_days(dt.date);
    int64_t tod_ms = ((int64_t)dt.time.hour * 3600 +
                      (int64_t)dt.time.minute * 60 +
                      (int64_t)dt.time.second) * 1000 +
                     (int64_t)dt.time.millisecond;
    int64_t epoch_ms = days * 86400000LL + tod_ms - (int64_t)utc_offset_min * 60000LL;
    return ig_instant(epoch_ms);
}

/* ==================== ISO 8601 Formatting & Parsing ==================== */

static bool ig_tmp_parse_digits(const char *s, size_t n, int32_t *out) {
    int32_t v = 0;
    for (size_t i = 0u; i < n; i++) {
        char c = s[i];
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    *out = v;
    return true;
}

bool ig_date_format_iso(ig_plain_date_t d, char *out, size_t cap) {
    if (!out || !ig_date_is_valid(d)) return false;
    int n;
    if (d.year < 0) {
        if (cap < 12u) return false;
        uint64_t ay = (uint64_t)(-(int64_t)d.year);
        n = snprintf(out, cap, "-%04llu-%02u-%02u",
                     (unsigned long long)ay, (unsigned)d.month, (unsigned)d.day);
    } else {
        if (cap < 11u) return false;
        n = snprintf(out, cap, "%04d-%02u-%02u",
                     (int)d.year, (unsigned)d.month, (unsigned)d.day);
    }
    return n > 0 && (size_t)n < cap;
}

bool ig_date_parse_iso(const char *s, ig_plain_date_t *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    int32_t y = 0, m = 0, d = 0;
    if (!ig_tmp_parse_digits(s, 4u, &y)) return false;
    if (s[4] != '-') return false;
    if (!ig_tmp_parse_digits(s + 5, 2u, &m)) return false;
    if (s[7] != '-') return false;
    if (!ig_tmp_parse_digits(s + 8, 2u, &d)) return false;
    const char *end = s + 10;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;
    ig_plain_date_t res = { neg ? -y : y, (uint8_t)m, (uint8_t)d };
    if (!ig_date_is_valid(res)) return false;
    *out = res;
    return true;
}

bool ig_time_format_iso(ig_plain_time_t t, bool include_ms, char *out, size_t cap) {
    if (!out || !ig_time_is_valid(t)) return false;
    int n;
    if (include_ms) {
        if (cap < 13u) return false;
        n = snprintf(out, cap, "%02u:%02u:%02u.%03u",
                     (unsigned)t.hour, (unsigned)t.minute,
                     (unsigned)t.second, (unsigned)t.millisecond);
    } else {
        if (cap < 9u) return false;
        n = snprintf(out, cap, "%02u:%02u:%02u",
                     (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
    }
    return n > 0 && (size_t)n < cap;
}

static bool ig_time_parse_prefix(const char *s, ig_plain_time_t *out, const char **out_end) {
    int32_t hh = 0, mm = 0, ss = 0;
    uint16_t ms = 0u;
    if (!ig_tmp_parse_digits(s, 2u, &hh) || s[2] != ':') return false;
    if (!ig_tmp_parse_digits(s + 3, 2u, &mm)) return false;
    const char *p = s + 5;
    if (*p == ':') {
        p++;
        if (!ig_tmp_parse_digits(p, 2u, &ss)) return false;
        p += 2;
        if (*p == '.') {
            p++;
            int32_t frac = 0;
            int digits = 0;
            while (*p >= '0' && *p <= '9') {
                if (digits < 3) frac = frac * 10 + (*p - '0');
                digits++;
                p++;
            }
            if (digits == 0) return false;
            while (digits < 3) { frac *= 10; digits++; }
            ms = (uint16_t)frac;
        }
    }
    ig_plain_time_t t = { (uint8_t)hh, (uint8_t)mm, (uint8_t)ss, ms };
    if (!ig_time_is_valid(t)) return false;
    *out = t;
    if (out_end) *out_end = p;
    return true;
}

bool ig_time_parse_iso(const char *s, ig_plain_time_t *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    const char *end = NULL;
    if (!ig_time_parse_prefix(s, out, &end)) return false;
    while (*end == ' ' || *end == '\t') end++;
    return *end == '\0';
}

bool ig_datetime_format_iso(ig_plain_datetime_t dt, bool include_ms, char *out, size_t cap) {
    if (!out || !ig_datetime_is_valid(dt)) return false;
    char dbuf[16], tbuf[16];
    if (!ig_date_format_iso(dt.date, dbuf, sizeof(dbuf))) return false;
    if (!ig_time_format_iso(dt.time, include_ms, tbuf, sizeof(tbuf))) return false;
    int n = snprintf(out, cap, "%sT%s", dbuf, tbuf);
    return n > 0 && (size_t)n < cap;
}

bool ig_datetime_parse_iso(const char *s, ig_plain_datetime_t *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    int32_t y = 0, m = 0, d = 0;
    if (!ig_tmp_parse_digits(s, 4u, &y) || s[4] != '-' ||
        !ig_tmp_parse_digits(s + 5, 2u, &m) || s[7] != '-' ||
        !ig_tmp_parse_digits(s + 8, 2u, &d)) {
        return false;
    }
    ig_plain_date_t pd = { neg ? -y : y, (uint8_t)m, (uint8_t)d };
    if (!ig_date_is_valid(pd)) return false;
    const char *p = s + 10;
    if (*p != 'T' && *p != 't' && *p != ' ') return false;
    p++;
    ig_plain_time_t pt;
    const char *end = NULL;
    if (!ig_time_parse_prefix(p, &pt, &end)) return false;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;
    out->date = pd;
    out->time = pt;
    return true;
}

bool ig_instant_format_iso(ig_instant_t inst, bool include_ms, char *out, size_t cap) {
    if (!out) return false;
    ig_plain_datetime_t dt = ig_instant_to_datetime(inst, 0);
    char dtbuf[32];
    if (!ig_datetime_format_iso(dt, include_ms, dtbuf, sizeof(dtbuf))) return false;
    int n = snprintf(out, cap, "%sZ", dtbuf);
    return n > 0 && (size_t)n < cap;
}

bool ig_instant_parse_iso(const char *s, ig_instant_t *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    int32_t y = 0, m = 0, d = 0;
    if (!ig_tmp_parse_digits(s, 4u, &y) || s[4] != '-' ||
        !ig_tmp_parse_digits(s + 5, 2u, &m) || s[7] != '-' ||
        !ig_tmp_parse_digits(s + 8, 2u, &d)) {
        return false;
    }
    ig_plain_date_t pd = { neg ? -y : y, (uint8_t)m, (uint8_t)d };
    if (!ig_date_is_valid(pd)) return false;
    const char *p = s + 10;
    if (*p != 'T' && *p != 't' && *p != ' ') return false;
    p++;
    ig_plain_time_t pt;
    const char *end = NULL;
    if (!ig_time_parse_prefix(p, &pt, &end)) return false;

    int32_t off_min = 0;
    if (*end == 'Z' || *end == 'z') {
        end++;
    } else if (*end == '+' || *end == '-') {
        int32_t sign = (*end == '-') ? -1 : 1;
        end++;
        int32_t oh = 0, om = 0;
        if (!ig_tmp_parse_digits(end, 2u, &oh)) return false;
        end += 2;
        if (*end == ':') end++;
        if (!ig_tmp_parse_digits(end, 2u, &om)) return false;
        end += 2;
        if (oh > 23 || om > 59) return false;
        off_min = sign * (oh * 60 + om);
    } else {
        return false;
    }
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;
    *out = ig_datetime_to_instant(ig_plain_datetime(pd, pt), off_min);
    return true;
}

/* ==================== Context Wall-Clock Queries ==================== */

bool ig_temporal_now_instant(const ig_ctx_t *ctx, ig_instant_t *out_inst,
                             int32_t *out_utc_offset_min) {
    int64_t ms = 0;
    int32_t off = 0;
    if (ctx && ctx->backend.now_wall_clock) {
        if (ctx->backend.now_wall_clock(ctx->backend.ud, &ms, &off)) {
            if (out_inst) *out_inst = ig_instant(ms);
            if (out_utc_offset_min) *out_utc_offset_min = off;
            return true;
        }
    }
#ifdef IG_TEMPORAL_FALLBACK_WALL_CLOCK
    if (IG_TEMPORAL_FALLBACK_WALL_CLOCK(NULL, &ms, &off)) {
        if (out_inst) *out_inst = ig_instant(ms);
        if (out_utc_offset_min) *out_utc_offset_min = off;
        return true;
    }
#endif
    /* Deterministic fallback: 2026-01-01T00:00:00.000Z */
    ig_plain_datetime_t def_dt = ig_plain_datetime(ig_plain_date(2026, 1u, 1u), ig_plain_time(0u, 0u, 0u, 0u));
    if (out_inst) *out_inst = ig_datetime_to_instant(def_dt, 0);
    if (out_utc_offset_min) *out_utc_offset_min = 0;
    return false;
}

ig_plain_datetime_t ig_temporal_now(const ig_ctx_t *ctx) {
    ig_instant_t inst = ig_instant(0);
    int32_t off = 0;
    (void)ig_temporal_now_instant(ctx, &inst, &off);
    return ig_instant_to_datetime(inst, off);
}

ig_plain_date_t ig_temporal_today(const ig_ctx_t *ctx) {
    return ig_temporal_now(ctx).date;
}
